// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include "radiosity.hpp"
#include "voxel_cones.hpp"

#include <motor/platform/global.h>
#include <motor/gfx/camera/generic_camera.h>
#include <motor/gfx/postprocess/hdr_postprocess_pipeline.h>
#include <motor/graphics/object/geometry_object.h>
#include <motor/graphics/object/msl_object.h>
#include <motor/std/vector>
#include <motor/math/utility/angle.hpp>
#include <motor/concurrent/global.h>
#include <motor/io/global.h>
#include <motor/log/global.h>
#include <motor/memory/global.h>

#include <chrono>
#include <cmath>

namespace this_file
{
using namespace motor::core::types;
namespace gfx = motor::graphics;

class my_app : public motor::application::app
{
    motor_this_typedefs( my_app );
    using vec3_t = motor::math::vec3f_t;
    using frontend_t = gfx::gen4::frontend_ptr_t;
    using backend_t = gfx::gen4::backend_t;
    using mat4_t = motor::math::mat4f_t;
    using vec4_t = motor::math::vec4f_t;
    using angle_t = motor::math::angle< float_t >;

    static constexpr uint_t width = 1280;
    static constexpr uint_t height = 720;
    gi::scene _world;
    gi::radiosity _radiosity;
    gi::voxel_cones _cones;
    gi::colors _direct, _indirect, _bounce, _next;
    gfx::geometry_object_t _mesh;
    gfx::msl_object_mtr_t _scene = nullptr;
    motor::gfx::generic_camera_t _camera;
    motor::gfx::hdr_postprocess_pipeline_t _pipe{ width, height };

    struct settings
    {
        int_t mode = 1; // Direct, Radiosity, Voxel cone tracing
        gi::lamp light;
        int_t bounces = 1;
        int_t cone = 1;
        float_t gain = 1.5f;
        bool_t indirect_only = false;
        bool_t show_walls = true;
        bool_t flat = false;
        bool_t animate = false;
        bool_t fxaa = true;
        float_t angle = 0.0f;
        float_t eye_height = gi::half_room;
    } _settings;

    settings _previous;
    bool_t _upload = false;
    float_t _phase = 0.0f;
    float_t _solve_ms = 0.0f;

    void_t on_init( void_t ) noexcept override
    {
        motor::application::window_info_t wi;
        wi.window_name = "03 | Cornell box | Global illumination";
        wi.w = width;
        wi.h = height;
        wi.gen = motor::application::graphics_generation::gen4_auto;
        this_t::send_window_message( this_t::create_window( wi ),
            []( motor::application::app::window_view & wnd )
        {
            wnd.send_message( motor::application::show_message( { true } ) );
            wnd.send_message( motor::application::vsync_message_t( { true } ) );
        } );

        _camera.make_perspective_fov(
            width, height, angle_t::degree_to_radian( 49.0f ), 0.1f, 50.0f );
        this_t::init_scene();
        _pipe.init();
        _pipe.on_resize_window( width, height );
        _pipe.set_bloom_enabled( false );
        _pipe.borrow_zpre_states()->access_render_state( 0,
            []( motor::graphics::render_state_sets_ref_t ss )
        {
            ss.clear_s.ss.do_color_clear = true;
            ss.clear_s.ss.clear_color = vec4_t( 0.018f, 0.021f, 0.027f, 0.0f );
            ss.polygon_s.do_change = true;
            ss.polygon_s.ss.do_activate = false;
            return true;
        } );
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t sv ) noexcept override
    {
        if( sv.close_changed ) this->close();
        if( sv.resize_changed && sv.resize_msg.w && sv.resize_msg.h )
        {
            _pipe.on_resize_window( uint_t( sv.resize_msg.w ), uint_t( sv.resize_msg.h ) );
        }
    }

    struct vertex
    {
        vec3_t pos, normal, albedo, indirect;
    };

    // Average only inside a single face, so no light crosses a hard edge.
    vec3_t corner( gi::surface const & face, size_t const x, size_t const y ) const noexcept
    {
        vec3_t sum;
        uint_t count = 0;
        for( size_t j = y ? y - 1 : 0; j <= y && j < face.rows; ++j )
        {
            for( size_t i = x ? x - 1 : 0; i <= x && i < face.cols; ++i )
            {
                size_t const id = face.first + j * face.cols + i;
                if( !_world.patches[ id ].active ) continue;
                sum += _indirect[ id ];
                ++count;
            }
        }
        return count == 0 ? vec3_t{} : sum / float_t( count );
    }

    void_t update_mesh( void_t )
    {
        auto & vb = _mesh.vertex_buffer();
        vb.resize( _world.patches.size() * 6 );
        vb.update< vertex >( [ & ]( vertex * const data, size_t const )
        {
            for( auto const & f : _world.faces )
            {
                auto const at = [ & ]( size_t const x, size_t const y, size_t const id )
                {
                    vec3_t const pos = f.center +
                                       f.u * ( 2.0f * float_t( x ) / float_t( f.cols ) - 1.0f ) +
                                       f.v * ( 2.0f * float_t( y ) / float_t( f.rows ) - 1.0f );
                    return vertex{ pos, f.n, f.albedo,
                        _settings.flat ? _indirect[ id ] : this_t::corner( f, x, y ) };
                };
                for( size_t y = 0; y < f.rows; ++y )
                {
                    for( size_t x = 0; x < f.cols; ++x )
                    {
                        size_t const id = f.first + y * f.cols + x;
                        auto * const dst = data + id * 6;
                        dst[ 0 ] = at( x, y, id );
                        dst[ 1 ] = at( x + 1, y, id );
                        dst[ 2 ] = at( x + 1, y + 1, id );
                        dst[ 3 ] = dst[ 0 ];
                        dst[ 4 ] = dst[ 2 ];
                        dst[ 5 ] = at( x, y + 1, id );
                    }
                }
            }
        } );
        _upload = true;
    }

    void_t solve( void_t )
    {
        using solve_clock = std::chrono::steady_clock;
        auto const start = solve_clock::now();
        if( _settings.mode == 1 )
        {
            _radiosity.solve( _world, _direct, _indirect, uint_t( _settings.bounces ) );
        }
        else
        {
            constexpr float_t angles[] = { 30.0f, 45.0f, 60.0f };
            _cones.aperture = angles[ _settings.cone ];
            _cones.solve( _world, _direct, _indirect );
            _bounce = _indirect;
            for( int_t i = 1; i < _settings.bounces; ++i )
            {
                // Inject only the preceding bounce, never the running sum.
                _cones.solve( _world, _bounce, _next );
                for( size_t j = 0; j < _indirect.size(); ++j )
                {
                    _indirect[ j ] += _next[ j ];
                }
                _bounce.swap( _next );
            }
        }
        _solve_ms =
            std::chrono::duration< float_t, std::milli >( solve_clock::now() - start ).count();
    }

    void_t update_scene( gfx::variable_set_t & vars ) const noexcept
    {
        auto const & light = _settings.light;
        vec4_t const lamp( light.x, 2.0f * gi::half_room, light.z, light.size );
        vars.data_variable< mat4_t >( "view" )->set( _camera.get_view_matrix() );
        vars.data_variable< vec4_t >( "lamp" )->set( lamp );
        vars.data_variable< float_t >( "intensity" )->set( light.intensity );
        vars.data_variable< float_t >( "gain" )->set( _settings.mode ? _settings.gain : 0.0f );
        vars.data_variable< int_t >( "indirect_only" )
            ->set( _settings.mode && _settings.indirect_only ? 1 : 0 );
    }

    void_t init_scene( void_t ) noexcept
    {
        _radiosity.prepare( _world );
        _cones.prepare( _world );
        gi::illuminate( _world, _settings.light, _direct );
        this_t::solve();

        gfx::vertex_buffer_t vb;
        for( auto const attribute :
            { gfx::vertex_attribute::position, gfx::vertex_attribute::normal,
                gfx::vertex_attribute::color0, gfx::vertex_attribute::texcoord0 } )
        {
            vb.add_layout_element( attribute, gfx::type::tfloat, gfx::type_struct::vec3 );
        }
        _mesh = gfx::geometry_object_t(
            "gi.geometry", gfx::primitive_type::triangles, std::move( vb ) );
        this_t::update_mesh();

        gfx::msl_object_t scene( "gi.scene" );
        scene.add( gfx::msl_api_type::msl_4_0, R"(
            library cornell
            {
                // Both boxes stand on the floor. Clip the rising segment to the top
                // of the box and intersect its two horizontal slabs in local space.
                float_t visible( vec3_t p, vec3_t ray, vec4_t frame, vec3_t bounds )
                {
                    vec2_t axis = frame.zw ;
                    vec2_t side = vec2_t( -frame.w, frame.z ) ;
                    vec2_t offset = p.xz - frame.xy ;
                    vec2_t o = vec2_t( dot( offset, axis ), dot( offset, side ) ) ;
                    vec2_t d = vec2_t( dot( ray.xz, axis ), dot( ray.xz, side ) ) ;
                    if( abs( d.x ) < 0.00001 ) d.x = 0.00001 ;
                    if( abs( d.y ) < 0.00001 ) d.y = 0.00001 ;
                    vec2_t a = ( -bounds.xz - o ) / d ;
                    vec2_t b = ( bounds.xz - o ) / d ;
                    vec2_t lo = min( a, b ) ;
                    vec2_t hi = max( a, b ) ;
                    float_t enter = max( max( lo.x, lo.y ), 0.0 ) ;
                    float_t leave = min( min( hi.x, hi.y ), ( bounds.y - p.y ) / ray.y ) ;
                    float_t pass_light = 1.0 ;
                    if( enter < leave ) pass_light = 0.0 ;
                    return pass_light ;
                }
            }

            config gi.scene
            {
                vertex_shader
                {
                    in vec3_t pos : position ;
                    in vec3_t nrm : normal ;
                    in vec3_t albedo : color0 ;
                    in vec3_t bounce : texcoord0 ;
                    mat4_t view : view ;
                    mat4_t proj : projection ;
                    out vec4_t pos : position ;
                    out vec3_t nrm : normal ;
                    out vec3_t tint : color0 ;
                    out vec3_t world : texcoord0 ;
                    out vec3_t gi_color : texcoord1 ;

                    void main()
                    {
                        out.pos = proj * view * vec4_t( in.pos, 1.0 ) ;
                        out.world = in.pos ;
                        out.nrm = in.nrm ;
                        out.gi_color = in.bounce ;
                        out.tint = in.albedo ;
                    }
                }
                pixel_shader
                {
                    in vec3_t nrm : normal ;
                    in vec3_t tint : color0 ;
                    in vec3_t world : texcoord0 ;
                    in vec3_t gi_color : texcoord1 ;
                    vec4_t lamp ;
                    float_t intensity ;
                    int_t indirect_only ;
                    float_t gain ;
                    vec4_t short_frame ;
                    vec4_t tall_frame ;
                    vec3_t short_bounds ;
                    vec3_t tall_bounds ;
                    out vec4_t hdr : color0 ;

                    void main()
                    {
                        vec3_t n = normalize( in.nrm ) ;
                        if( indirect_only != 0 )
                        {
                            out.hdr = vec4_t( in.gi_color * gain, 1.0 ) ;
                            return ;
                        }
                        if( n.y < -0.99 )
                        {
                            vec2_t edge = abs( in.world.xz - lamp.xz ) ;
                            if( max( edge.x, edge.y ) <= lamp.w * 0.5 )
                            {
                                out.hdr = vec4_t( intensity, intensity, intensity, 1.0 ) ;
                                return ;
                            }
                        }

                        vec3_t p = in.world + n * 0.001 ;
                        float_t irradiance = 0.0 ;
                        if( n.y > -0.99 && intensity > 0.0 )
                        {
                            // Fixed low-discrepancy samples on the square light.
                            // The two cosines and inverse-square falloff reduce to
                            // dot(n,ray) * ray.y / distance^4 for a downward emitter.
                            // Shift the sequence in world space to break up shadow bands.
                            float_t phase = fract( dot( p, vec3_t( 31.71, 45.37, 17.83 ) ) ) ;
                            float_t u = fract( phase * 52.9829 ) / 64.0 ;
                            float_t v = fract( phase * 23.5731 ) ;
                            for( int_t i = 0; i < 64; ++i )
                            {
                                vec3_t ray = lamp.xyz - p + vec3_t( u - 0.5, 0.0, v - 0.5 ) * lamp.w ;
                                u += 0.015625 ;
                                v = fract( v + 0.61803399 ) ;
                                float_t cosine = max( dot( n, ray ), 0.0 ) ;
                                float_t r2 = dot( ray, ray ) ;
                                float_t visibility = 1.0 ;
                                if( cosine > 0.0 )
                                {
                                    visibility = msl.cornell.visible( p, ray, short_frame, short_bounds ) ;
                                    visibility *= msl.cornell.visible( p, ray, tall_frame, tall_bounds ) ;
                                }
                                irradiance += visibility * cosine * ray.y / ( r2 * r2 ) ;
                            }
                        }

                        float_t power = intensity * lamp.w * lamp.w ;
                        float_t direct = irradiance / ( 64.0 * 3.14159265 ) ;
                        out.hdr = vec4_t( in.tint * ( power * direct ) + in.gi_color * gain, 1.0 ) ;
                    }
                }
            } )" );
        scene.link_geometry( _mesh.name() );

        auto vars = motor::shared( gfx::variable_set_t() );
        this_t::update_scene( *vars );
        vars->data_variable< mat4_t >( "proj" )->set( _camera.get_proj_matrix() );
        vars->data_variable< vec4_t >( "short_frame" )->set( _world.short_box.frame );
        vars->data_variable< vec4_t >( "tall_frame" )->set( _world.tall_box.frame );
        vars->data_variable< vec3_t >( "short_bounds" )->set( _world.short_box.bounds );
        vars->data_variable< vec3_t >( "tall_bounds" )->set( _world.tall_box.bounds );
        scene.add_variable_set( motor::move( vars ) );
        _scene = motor::shared( std::move( scene ) );
    }

    void_t on_graphics( motor::application::app::graphics_data_in_t gd ) noexcept override
    {
        if( _settings.animate )
        {
            _phase = std::fmod( _phase + gd.sec_dt * 0.6f, angle_t::degree_to_radian( 360.0f ) );
            _settings.light.x = 1.2f * std::sin( _phase );
            _settings.light.z = 0.55f * std::cos( _phase );
        }

        // Camera and display settings never invalidate world-space transport.
        bool_t const moved = _settings.light != _previous.light;
        if( moved ) gi::illuminate( _world, _settings.light, _direct );
        bool_t const changed = moved || _settings.mode != _previous.mode ||
                               _settings.bounces != _previous.bounces ||
                               _settings.cone != _previous.cone;
        if( _settings.mode && changed ) this_t::solve();
        if( _settings.mode && ( changed || _settings.flat != _previous.flat ) )
        {
            this_t::update_mesh();
        }
        _previous = _settings;

        float_t const a = angle_t::degree_to_radian( _settings.angle );
        vec3_t const right( std::cos( a ), 0, -std::sin( a ) );
        vec3_t const offset = right * 0.65f;
        vec3_t const eye( 9.35f * std::sin( a ), _settings.eye_height, 9.35f * std::cos( a ) );
        _camera.look_at( eye - offset, { 0, 1, 0 }, vec3_t( 0, gi::half_room, 0 ) - offset );
        this_t::update_scene( *_scene->borrow_variable_set( 0 ).vs );
        _pipe.set_fxaa_enabled( _settings.fxaa );
    }

    void_t on_first_frame( window_id_t const, frontend_t const fe,
        motor::application::app::render_data_in_t ) noexcept override
    {
        _pipe.init_render( fe );
        fe->configure< gfx::geometry_object_t >( &_mesh );
        fe->configure< gfx::msl_object_t >( _scene );
        _upload = false;
    }

    void_t on_render( window_id_t const, frontend_t const fe,
        motor::application::app::render_data_in_t ) noexcept override
    {
        using status_t = motor::gfx::postprocess_status_t;
        auto const scene = status_t::from_state( fe->decode( _scene ), "scene" );
        if( scene.state != status_t::state_type::ready ) return;

        if( _upload )
        {
            fe->update( &_mesh );
            _upload = false;
        }
        backend_t::render_detail draw;
        draw.num_elems = ( _settings.show_walls ? _world.patches.size() : _world.first_wall ) * 6;
        fe->use( _pipe.borrow_hdr_fb( 0 ) );
        fe->push( _pipe.borrow_zpre_states() );
        fe->render( _scene, draw );
        fe->pop( backend_t::pop_type::render_state );
        fe->unuse( backend_t::unuse_type::framebuffer );
        _pipe.render( fe );
    }

    bool_t on_tool( window_id_t const, motor::application::app::tool_data_ref_t ) noexcept override
    {
        ImGui::SetNextWindowPos( ImVec2( 28, 32 ), ImGuiCond_FirstUseEver );
        ImGui::SetNextWindowSize( ImVec2( 330, 0 ), ImGuiCond_Once );
        if( ImGui::Begin( "Global illumination" ) )
        {
            auto & s = _settings;
            auto const flags = ImGuiSliderFlags_AlwaysClamp;
            ImGui::PushItemWidth( -116.0f );
            ImGui::RadioButton( "Direct", &s.mode, 0 );
            ImGui::SameLine();
            ImGui::RadioButton( "Radiosity", &s.mode, 1 );
            ImGui::SameLine();
            ImGui::RadioButton( "Voxel cones", &s.mode, 2 );

            ImGui::SeparatorText( "Light transport" );
            ImGui::BeginDisabled( s.mode == 0 );
            ImGui::SliderInt( "Bounces", &s.bounces, 1, 5, "%d", flags );
            ImGui::SliderFloat( "GI gain", &s.gain, 0.0f, 4.0f, "%.2f", flags );
            ImGui::BeginDisabled( s.mode != 2 );
            ImGui::Combo( "Cone angle", &s.cone,
                "30 deg\0"
                "45 deg\0"
                "60 deg\0" );
            ImGui::EndDisabled();
            ImGui::Checkbox( "Indirect only", &s.indirect_only );
            ImGui::SameLine();
            ImGui::Checkbox( "Flat patches", &s.flat );
            ImGui::EndDisabled();
            if( s.mode )
            {
                ImGui::Text(
                    "%u patches   Last solve %.2f ms", uint_t( _world.patches.size() ), _solve_ms );
            }
            else
                ImGui::TextUnformatted( "Direct illumination only" );

            ImGui::SeparatorText( "Ceiling light" );
            ImGui::SliderFloat( "Intensity", &s.light.intensity, 0.0f, 350.0f, "%.0f", flags );
            ImGui::SliderFloat( "Size", &s.light.size, 0.5f, 3.0f, "%.2f", flags );
            ImGui::BeginDisabled( s.animate );
            ImGui::SliderFloat( "Light X", &s.light.x, -1.25f, 1.25f, "%.2f", flags );
            ImGui::SliderFloat( "Light Z", &s.light.z, -1.25f, 1.25f, "%.2f", flags );
            ImGui::EndDisabled();
            ImGui::Checkbox( "Move light", &s.animate );

            ImGui::SeparatorText( "Camera" );
            ImGui::SliderFloat( "Orbit", &s.angle, -12.0f, 19.0f, "%.0f deg", flags );
            ImGui::SliderFloat( "Eye height", &s.eye_height, 1.0f, 4.5f, "%.2f", flags );
            ImGui::Checkbox( "Draw side walls", &s.show_walls );
            if( ImGui::IsItemHovered() )
            {
                ImGui::SetTooltip( "Hidden walls still reflect light into the room." );
            }
            ImGui::SameLine();
            ImGui::Checkbox( "FXAA", &s.fxaa );
            if( ImGui::Button( "Reset" ) )
            {
                _settings = settings{};
                _phase = 0.0f;
            }
            ImGui::PopItemWidth();
        }
        ImGui::End();
        return true;
    }

    void_t on_last_frame( window_id_t const, frontend_t const fe,
        motor::application::app::render_data_in_t ) noexcept override
    {
        fe->release< gfx::msl_object_t >( _scene );
        fe->release< gfx::geometry_object_t >( &_mesh );
        _pipe.release_render( fe );
    }

    void_t on_shutdown( void_t ) noexcept override
    {
        motor::release( motor::move( _scene ) );
        _pipe.release();
    }
};
} // namespace this_file

int main( void )
{
    motor::application::carrier_mtr_t carrier =
        motor::platform::global_t::create_carrier( motor::shared( this_file::my_app() ) );
    auto const ret = carrier->exec();
    motor::release( motor::move( carrier ) );
    motor::io::global::deinit();
    motor::concurrent::global::deinit();
    motor::log::global::deinit();
    motor::memory::global::dump_to_std();
    return ret;
}
