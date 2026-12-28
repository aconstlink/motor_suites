// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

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

#include <algorithm>
#include <cmath>

namespace this_file
{
using namespace motor::core::types;
namespace gfx = motor::graphics;

class my_app : public motor::application::app
{
    motor_this_typedefs( my_app );
    using vec3_t = motor::math::vec3f_t;
    using vec3_cref_t = motor::math::vec3f_cref_t;
    using frontend_t = gfx::gen4::frontend_ptr_t;
    using backend_t = gfx::gen4::backend_t;
    using mat4_t = motor::math::mat4f_t;
    using vec4_t = motor::math::vec4f_t;
    using angle_t = motor::math::angle< float_t >;

    static constexpr uint_t width = 1280;
    static constexpr uint_t height = 720;
    static constexpr float_t half_room = 2.75f;

    // Both the mesh and the shadow rays use the same floor plans.
    struct block
    {
        vec4_t frame;  // Center in XZ and the local X axis in XZ.
        vec3_t bounds; // Half width, full height and half depth.

        block( float_t const x, float_t const z, float_t const degrees, float_t const h ) noexcept
            : frame( x, z, std::cos( angle_t::degree_to_radian( degrees ) ),
                  std::sin( angle_t::degree_to_radian( degrees ) ) ),
              bounds( 0.825f, h, 0.825f )
        {
        }
    };

    block const _short_box{ -1.48f, 0.68f, 28.0f, 1.65f };
    block const _tall_box{ 1.46f, -0.76f, -26.0f, 3.3f };
    motor::gfx::hdr_postprocess_pipeline_t _pipe{ width, height };
    // The pipeline owns both input sheets.
    motor::wire::inputs_ptr_t _ssao_inputs = nullptr;
    motor::wire::inputs_ptr_t _ssdo_inputs = nullptr;
    gfx::geometry_object_t _mesh;
    gfx::msl_object_mtr_t _scene = nullptr;
    motor::gfx::generic_camera_t _camera;

    struct settings
    {
        int_t mode = 2; // Off, SSAO, SSDO
        int_t view = 0; // Composite, visibility, indirect light
        bool_t fxaa = true;

        float_t radius = 2.0f;
        float_t bias = 0.025f;
        float_t strength = 1.35f;
        int_t blur_radius = 4;
        float_t depth_threshold = 0.15f;
        float_t normal_power = 8.0f;

        float_t light_x = 0.0f;
        float_t light_z = 0.55f;
        float_t wall_gain = 5.0f;
        float_t intensity = 145.0f;
        float_t size = 1.8f;
        bool_t shadows = true;
        bool_t animate = false;

        float_t directionality = 0.7f;
        bool_t enable_bounce = true;
        float_t bounce = 4.0f;
        float_t angle = 0.0f;
        float_t eye_height = half_room;
    } _settings;
    float_t _phase = 0.0f;

    void_t on_init( void_t ) noexcept override
    {
        motor::application::window_info_t wi;
        wi.window_name = "13 | Cornell box | Screen-space directional occlusion";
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
        _pipe.set_map_to_screen_texture_temp( "gfx.postprocess.fb.full.hdr.3.0" );
        auto const inputs = _pipe.inputs();
        _ssao_inputs = inputs.at( "ssao" );
        _ssdo_inputs = inputs.at( "ssdo" );

        // Color, view-space normals and depth share a single pass.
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
        vec3_t pos, normal;
        vec4_t albedo; // W selects the adjustable side walls.
    };

    static void_t face( motor::vector< vertex > & vertices, vec3_cref_t center, vec3_cref_t u,
        vec3_cref_t v, vec3_cref_t color, bool_t const wall = false ) noexcept
    {
        vec3_t const normal = u.crossed( v ).normalized();
        vec3_t const a = center - u - v;
        vec3_t const b = center + u - v;
        vec3_t const c = center + u + v;
        vec3_t const d = center - u + v;
        for( auto const & p : { a, b, c, a, c, d } )
        {
            vertices.push_back( { p, normal, vec4_t( color, wall ? 1.0f : 0.0f ) } );
        }
    }

    static void_t box(
        motor::vector< vertex > & vertices, block const & b, vec3_cref_t color ) noexcept
    {
        auto const & f = b.frame;
        vec3_t const x = vec3_t( f.z(), 0, f.w() ) * b.bounds.x();
        vec3_t const y( 0, b.bounds.y() * 0.5f, 0 );
        vec3_t const z = vec3_t( -f.w(), 0, f.z() ) * b.bounds.z();
        vec3_t const center( f.x(), y.y(), f.y() );

        face( vertices, center + y, z, x, color );
        face( vertices, center + x, y, z, color );
        face( vertices, center - x, z, y, color );
        face( vertices, center + z, x, y, color );
        face( vertices, center - z, y, x, color );
    }

    void_t update_scene( gfx::variable_set_t & vars ) const noexcept
    {
        vec4_t const lamp( _settings.light_x, 2.0f * half_room, _settings.light_z, _settings.size );
        vars.data_variable< mat4_t >( "view" )->set( _camera.get_view_matrix() );
        vars.data_variable< vec4_t >( "lamp" )->set( lamp );
        vars.data_variable< float_t >( "intensity" )->set( _settings.intensity );
        vars.data_variable< float_t >( "wall_gain" )->set( _settings.wall_gain );
        vars.data_variable< int_t >( "shadows" )->set( int_t( _settings.shadows ) );
    }

    void_t init_scene( void_t ) noexcept
    {
        motor::vector< vertex > vertices;
        vec3_t const white( 0.82f, 0.82f, 0.82f );
        vec3_t const x( half_room, 0, 0 );
        vec3_t const y( 0, half_room, 0 );
        vec3_t const z( 0, 0, half_room );

        // Open front. The panel is evaluated on the ceiling in the pixel shader.
        face( vertices, { 0, 0, 0 }, z, x, white );
        face( vertices, y + y, x, z, white );
        face( vertices, y - z, x, y, white );
        face( vertices, y - x, y, z, { 0.86f, 0.012f, 0.006f }, true );
        face( vertices, y + x, z, y, { 0.009f, 0.68f, 0.024f }, true );
        box( vertices, _short_box, white );
        box( vertices, _tall_box, white );

        gfx::vertex_buffer_t vb;
        vb.add_layout_element(
            gfx::vertex_attribute::position, gfx::type::tfloat, gfx::type_struct::vec3 );
        vb.add_layout_element(
            gfx::vertex_attribute::normal, gfx::type::tfloat, gfx::type_struct::vec3 );
        vb.add_layout_element(
            gfx::vertex_attribute::color0, gfx::type::tfloat, gfx::type_struct::vec4 );
        vb.resize( vertices.size() ).update< vertex >( [ & ]( vertex * const dst, size_t const ) {
            std::copy( vertices.begin(), vertices.end(), dst );
        } );
        _mesh = gfx::geometry_object_t(
            "ssdo.geometry", gfx::primitive_type::triangles, std::move( vb ) );

        gfx::msl_object_t scene( "ssdo.scene" );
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

            config ssdo.scene
            {
                vertex_shader
                {
                    in vec3_t pos : position ;
                    in vec3_t nrm : normal ;
                    in vec4_t albedo : color0 ;
                    float_t wall_gain ;
                    mat4_t view : view ;
                    mat4_t proj : projection ;
                    out vec4_t pos : position ;
                    out vec3_t nrm : normal ;
                    out vec3_t tint : color0 ;
                    out vec3_t world : texcoord0 ;
                    out vec3_t view_nrm : texcoord1 ;

                    void main()
                    {
                        out.pos = proj * view * vec4_t( in.pos, 1.0 ) ;
                        out.world = in.pos ;
                        out.nrm = in.nrm ;
                        out.view_nrm = ( view * vec4_t( in.nrm, 0.0 ) ).xyz ;
                        // Only the walls are boosted. Color on white surfaces comes from SSDO.
                        out.tint = in.albedo.xyz ;
                        if( in.albedo.w > 0.5 ) out.tint = in.albedo.xyz * wall_gain ;
                    }
                }
                pixel_shader
                {
                    in vec3_t nrm : normal ;
                    in vec3_t tint : color0 ;
                    in vec3_t world : texcoord0 ;
                    in vec3_t view_nrm : texcoord1 ;
                    vec4_t lamp ;
                    float_t intensity ;
                    int_t shadows ;
                    vec4_t short_frame ;
                    vec4_t tall_frame ;
                    vec3_t short_bounds ;
                    vec3_t tall_bounds ;
                    out vec4_t hdr : color0 ;
                    out vec4_t normals : color1 ;

                    void main()
                    {
                        vec3_t n = normalize( in.nrm ) ;
                        out.normals = vec4_t( normalize( in.view_nrm ) * 0.5 + 0.5, 1.0 ) ;
                        if( n.y < -0.99 )
                        {
                            vec2_t edge = abs( in.world.xz - lamp.xz ) ;
                            if( max( edge.x, edge.y ) <= lamp.w * 0.5 )
                            {
                                // Keep the emitter out of the diffuse SSDO bounce.
                                out.normals.w = 0.0 ;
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
                                if( shadows != 0 && cosine > 0.0 )
                                {
                                    visibility = msl.cornell.visible( p, ray, short_frame, short_bounds ) ;
                                    visibility *= msl.cornell.visible( p, ray, tall_frame, tall_bounds ) ;
                                }
                                irradiance += visibility * cosine * ray.y / ( r2 * r2 ) ;
                            }
                        }

                        float_t power = intensity * lamp.w * lamp.w ;
                        float_t direct = irradiance / ( 64.0 * 3.14159265 ) ;
                        // A little neutral fill keeps the unlit faces readable.
                        out.hdr = vec4_t( in.tint * ( power * ( direct + 0.001 ) ), 1.0 ) ;
                    }
                }
            } )" );
        scene.link_geometry( _mesh.name() );

        auto vars = motor::shared( gfx::variable_set_t() );
        this_t::update_scene( *vars );
        vars->data_variable< mat4_t >( "proj" )->set( _camera.get_proj_matrix() );
        vars->data_variable< vec4_t >( "short_frame" )->set( _short_box.frame );
        vars->data_variable< vec4_t >( "tall_frame" )->set( _tall_box.frame );
        vars->data_variable< vec3_t >( "short_bounds" )->set( _short_box.bounds );
        vars->data_variable< vec3_t >( "tall_bounds" )->set( _tall_box.bounds );
        scene.add_variable_set( motor::move( vars ) );
        _scene = motor::shared( std::move( scene ) );
    }

    int_t debug_view( void_t ) const noexcept
    {
        if( _settings.mode == 0 ) return 0;
        if( _settings.mode == 1 && _settings.view == 2 ) return 0;
        return _settings.view;
    }

    vec3_t light_direction( void_t ) const noexcept
    {
        // SSDO takes one view-space direction. Use the panel seen from the room center.
        vec4_t const toward_light( _settings.light_x, half_room, _settings.light_z, 0.0f );
        return ( _camera.get_view_matrix() * toward_light ).xyz().normalized();
    }

    void_t update_occlusion( void_t ) noexcept
    {
        auto const & projection = _camera.get_proj_matrix();
        _pipe.set_fxaa_enabled( _settings.fxaa && this_t::debug_view() == 0 );
        if( _settings.mode == 0 )
        {
            _pipe.set_ssao( false, projection );
            _pipe.set_ssdo( false, projection );
            return;
        }

        // Selecting either effect automatically replaces the other.
        if( _settings.mode == 1 )
            _pipe.set_ssao( true, projection );
        else
            _pipe.set_ssdo( true, projection );

        // Keep the search and filter controls identical across both methods.
        auto * const inputs = _settings.mode == 1 ? _ssao_inputs : _ssdo_inputs;
        auto const set = [ inputs ]( char_cptr_t const name, float_t const value )
        {
            inputs->borrow_by_cast< motor::wire::is_float_t >( name )->set_value( value );
        };
        using int_slot_t = motor::wire::input_slot< int_t >;
        set( "radius", _settings.radius );
        set( "bias", _settings.bias );
        set( "strength", _settings.strength );
        set( "depth_threshold", _settings.depth_threshold );
        set( "normal_power", _settings.normal_power );
        inputs->borrow_by_cast< int_slot_t >( "blur_radius" )->set_value( _settings.blur_radius );

        if( _settings.mode == 1 )
        {
            inputs->borrow_by_cast< int_slot_t >( "normal_guided" )->set_value( 1 );
            inputs->borrow_by_cast< int_slot_t >( "ao_only" )->set_value( this_t::debug_view() );
            return;
        }

        set( "directionality", _settings.directionality );
        set( "bounce", _settings.enable_bounce ? _settings.bounce : 0.0f );
        inputs->borrow_by_cast< int_slot_t >( "debug_view" )->set_value( this_t::debug_view() );
        using direction_slot_t = motor::wire::input_slot< vec3_t >;
        inputs->borrow_by_cast< direction_slot_t >( "light_direction" )
            ->set_value( this_t::light_direction() );
    }

    void_t on_graphics( motor::application::app::graphics_data_in_t gd ) noexcept override
    {
        if( _settings.animate )
        {
            _phase = std::fmod( _phase + gd.sec_dt * 0.6f, angle_t::degree_to_radian( 360.0f ) );
            _settings.light_x = 1.2f * std::sin( _phase );
            _settings.light_z = 0.55f * std::cos( _phase );
        }

        // Frame the scene to the right of the controls throughout the orbit.
        float_t const a = angle_t::degree_to_radian( _settings.angle );
        vec3_t const right( std::cos( a ), 0, -std::sin( a ) );
        vec3_t const offset = right * 0.65f;
        vec3_t const eye( 9.35f * std::sin( a ), _settings.eye_height, 9.35f * std::cos( a ) );
        _camera.look_at( eye - offset, { 0, 1, 0 }, vec3_t( 0, half_room, 0 ) - offset );

        this_t::update_scene( *_scene->borrow_variable_set( 0 ).vs );
        this_t::update_occlusion();
    }

    void_t on_first_frame( window_id_t const, frontend_t const fe,
        motor::application::app::render_data_in_t ) noexcept override
    {
        _pipe.init_render( fe );
        fe->configure< gfx::geometry_object_t >( &_mesh );
        fe->configure< gfx::msl_object_t >( _scene );
    }

    void_t on_render( window_id_t const, frontend_t const fe,
        motor::application::app::render_data_in_t ) noexcept override
    {
        using status_t = motor::gfx::postprocess_status_t;
        auto const scene = status_t::from_state( fe->decode( _scene ), "scene" );
        if( scene.state != status_t::state_type::ready ) return;

        fe->use( _pipe.borrow_hdr_fb( 0 ) );
        fe->push( _pipe.borrow_zpre_states() );
        fe->render( _scene, backend_t::render_detail{} );
        fe->pop( backend_t::pop_type::render_state );
        fe->unuse( backend_t::unuse_type::framebuffer );
        _pipe.render( fe, this_t::debug_view() != 0 );
    }

    bool_t on_tool( window_id_t const, motor::application::app::tool_data_ref_t ) noexcept override
    {
        ImGui::SetNextWindowPos( ImVec2( 32, 32 ), ImGuiCond_FirstUseEver );
        ImGui::SetNextWindowSize( ImVec2( 324, 0 ), ImGuiCond_Once );
        if( ImGui::Begin( "Cornell box" ) )
        {
            ImGui::PushItemWidth( -124.0f );
            ImGui::RadioButton( "Off", &_settings.mode, 0 );
            ImGui::SameLine();
            ImGui::RadioButton( "SSAO", &_settings.mode, 1 );
            ImGui::SameLine();
            ImGui::RadioButton( "SSDO", &_settings.mode, 2 );
            ImGui::SameLine();
            if( ImGui::Button( "Reset" ) )
            {
                _settings = settings{};
                _phase = 0.0f;
            }

            _settings.view = this_t::debug_view();
            ImGui::BeginDisabled( _settings.mode == 0 );
            ImGui::Combo( "View", &_settings.view,
                _settings.mode == 2 ? "Composite\0Visibility\0Indirect light\0"
                                    : "Composite\0Visibility\0" );
            ImGui::EndDisabled();

            auto const slider = []( char_cptr_t const name, float_t & value, float_t const low,
                                    float_t const high, char_cptr_t const format = "%.2f" )
            {
                ImGui::SliderFloat( name, &value, low, high, format, ImGuiSliderFlags_AlwaysClamp );
            };

            ImGui::SeparatorText( "Ceiling light" );
            slider( "Intensity", _settings.intensity, 0.0f, 350.0f, "%.0f" );
            slider( "Size", _settings.size, 0.5f, 3.0f );
            ImGui::BeginDisabled( _settings.animate );
            slider( "Light X", _settings.light_x, -1.25f, 1.25f );
            slider( "Light Z", _settings.light_z, -1.25f, 1.25f );
            ImGui::EndDisabled();
            ImGui::Checkbox( "Shadows", &_settings.shadows );
            ImGui::SameLine();
            ImGui::Checkbox( "Move light", &_settings.animate );
            slider( "Wall gain", _settings.wall_gain, 1.0f, 12.0f, "%.1f" );
            if( ImGui::IsItemHovered() )
            {
                ImGui::SetTooltip(
                    "Use 1 for unscaled walls. Higher values emphasize color transfer." );
            }

            ImGui::SeparatorText( "SSDO" );
            ImGui::BeginDisabled( _settings.mode != 2 );
            slider( "Directionality", _settings.directionality, 0.0f, 1.0f );
            ImGui::Checkbox( "##enable_bounce", &_settings.enable_bounce );
            ImGui::SameLine();
            ImGui::BeginDisabled( !_settings.enable_bounce );
            slider( "Bounce", _settings.bounce, 0.0f, 4.0f );
            ImGui::EndDisabled();
            ImGui::EndDisabled();

            ImGui::SeparatorText( "Occlusion" );
            ImGui::BeginDisabled( _settings.mode == 0 );
            slider( "Radius", _settings.radius, 0.01f, 5.0f );
            slider( "Bias", _settings.bias, 0.0f, 0.5f, "%.3f" );
            slider( "Strength", _settings.strength, 0.0f, 8.0f );

            ImGui::SeparatorText( "Bilateral filter" );
            ImGui::SliderInt( "Blur radius", &_settings.blur_radius, 0, 8, "%d px",
                ImGuiSliderFlags_AlwaysClamp );
            ImGui::BeginDisabled( _settings.blur_radius == 0 );
            ImGui::SliderFloat( "Depth threshold", &_settings.depth_threshold, 0.001f, 1.0f, "%.3f",
                ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic );
            slider( "Normal power", _settings.normal_power, 0.0f, 64.0f, "%.1f" );
            ImGui::EndDisabled();
            ImGui::EndDisabled();

            ImGui::SeparatorText( "Camera" );
            slider( "Orbit", _settings.angle, -12.0f, 19.0f, "%.0f deg" );
            slider( "Eye height", _settings.eye_height, 1.0f, 4.5f );
            ImGui::BeginDisabled( this_t::debug_view() != 0 );
            ImGui::Checkbox( "FXAA", &_settings.fxaa );
            ImGui::EndDisabled();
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
        _ssao_inputs = nullptr;
        _ssdo_inputs = nullptr;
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
