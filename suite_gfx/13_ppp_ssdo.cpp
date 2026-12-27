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

        float_t radius = 1.3f;
        float_t bias = 0.025f;
        float_t strength = 2.2f;
        int_t blur_radius = 4;
        float_t depth_threshold = 0.15f;
        float_t normal_power = 8.0f;

        float_t azimuth = -48.0f;
        float_t elevation = 32.0f;
        float_t directionality = 0.85f;
        float_t bounce = 2.4f;
        bool_t animate = false;

        float_t angle = 10.0f;
        float_t eye_height = 3.9f;
    } _settings;

    void_t on_init( void_t ) noexcept override
    {
        motor::application::window_info_t wi;
        wi.window_name = "13 | Screen-space directional occlusion";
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
            width, height, angle_t::degree_to_radian( 41.0f ), 0.1f, 50.0f );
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
            ss.clear_s.ss.clear_color = vec4_t( 0.13f, 0.18f, 0.25f, 0.0f );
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
        vec3_t pos, normal, color;
    };

    static void_t box( motor::vector< vertex > & vertices, vec3_cref_t lo, vec3_cref_t hi,
        vec3_cref_t color ) noexcept
    {
        auto const face = [ & ]( vec3_cref_t a, vec3_cref_t b, vec3_cref_t c, vec3_cref_t d,
                              vec3_cref_t normal, float_t const light )
        {
            for( auto const & p : { a, b, c, a, c, d } )
            {
                vertices.push_back( { p, normal, color * light } );
            }
        };
        vec3_t const x( hi.x() - lo.x(), 0, 0 );
        vec3_t const y( 0, hi.y() - lo.y(), 0 );
        vec3_t const z( 0, 0, hi.z() - lo.z() );

        face( lo + y, hi - x, hi, hi - z, { 0, 1, 0 }, 1.0f );
        face( lo, lo + x, hi - y, lo + z, { 0, -1, 0 }, 0.4f );
        face( lo + z, hi - y, hi, hi - x, { 0, 0, 1 }, 0.75f );
        face( lo, lo + y, hi - z, lo + x, { 0, 0, -1 }, 0.55f );
        face( lo + x, hi - z, hi, hi - y, { 1, 0, 0 }, 0.72f );
        face( lo, lo + z, hi - x, lo + y, { -1, 0, 0 }, 0.72f );
    }

    static void_t sphere( motor::vector< vertex > & vertices, vec3_cref_t center,
        float_t const radius, vec3_cref_t color ) noexcept
    {
        constexpr uint_t rings = 40, slices = 80;
        auto const point = [ & ]( uint_t const ring, uint_t const slice ) -> vertex
        {
            float_t const phi = angle_t::degree_to_radian( 180.0f * ring / rings );
            float_t const theta = angle_t::degree_to_radian( 360.0f * slice / slices );
            float_t const r = ring == 0 || ring == rings ? 0.0f : std::sin( phi );
            vec3_t const n( r * std::cos( theta ), std::cos( phi ), r * std::sin( theta ) );

            // Keep the smooth radial normal independent of the baked face lighting.
            float_t const light = 0.65f + 0.35f * n.dot( vec3_t( -0.48f, 0.8f, 0.36f ) );
            return { center + n * radius, n, color * light };
        };

        for( uint_t i = 0; i < rings; ++i )
        {
            auto a = point( i, 0 );
            auto b = point( i + 1, 0 );
            for( uint_t j = 1; j <= slices; ++j )
            {
                auto const c = point( i, j % slices );
                auto const d = point( i + 1, j % slices );
                // Close the seam exactly and emit a single triangle at each pole.
                if( i > 0 ) vertices.insert( vertices.end(), { a, c, d } );
                if( i + 1 < rings ) vertices.insert( vertices.end(), { a, d, b } );
                a = c;
                b = d;
            }
        }
    }

    void_t init_scene( void_t ) noexcept
    {
        motor::vector< vertex > vertices;
        vec3_t const plaster( 4.1f, 4.1f, 4.1f );
        vec3_t const porcelain( 6.0f, 6.0f, 6.0f );
        vec3_t const coral( 15.0f, 0.48f, 0.19f );
        vec3_t const blue( 0.08f, 4.2f, 15.0f );
        vec3_t const amber( 14.0f, 5.3f, 0.16f );

        // Static face colors keep the unoccluded image identical for all light directions.
        // Leave the walls and the adjacent floor visible together for screen-space transfer.
        this_t::box( vertices, { -10, -0.2f, -4 }, { 10, 0, 7 }, plaster );
        this_t::box( vertices, { -10, 0, -2.35f }, { 10, 6, -2.15f }, plaster );
        this_t::box( vertices, { -2.85f, 0, -2.15f }, { -2.65f, 3.45f, 0.6f }, coral );
        this_t::box( vertices, { 2.65f, 0, -2.15f }, { 2.85f, 2.65f, 0.3f }, blue );

        // Stepped white plinth with a warm source above and a cool one at the right.
        this_t::box( vertices, { -1.05f, 0, -2.15f }, { 0.65f, 1.15f, -0.18f }, porcelain );
        this_t::box( vertices, { 0.65f, 0, -2.15f }, { 2.65f, 0.52f, 0.18f }, porcelain );
        this_t::sphere( vertices, { -0.2f, 1.9f, -1.02f }, 0.75f, amber );
        this_t::sphere( vertices, { 1.93f, 1.12f, -0.64f }, 0.6f, porcelain );
        this_t::sphere( vertices, { -1.92f, 0.64f, -0.08f }, 0.64f, porcelain );

        // A close pair on the flat floor isolates the reflected color from the wall corners.
        this_t::box( vertices, { 0.18f, 0, 0.52f }, { 1.04f, 0.86f, 1.38f }, coral );
        this_t::sphere( vertices, { -0.25f, 0.38f, 1.07f }, 0.38f, porcelain );

        gfx::vertex_buffer_t vb;
        for( auto const attribute : { gfx::vertex_attribute::position,
                 gfx::vertex_attribute::normal, gfx::vertex_attribute::color0 } )
        {
            vb.add_layout_element( attribute, gfx::type::tfloat, gfx::type_struct::vec3 );
        }
        vb.resize( vertices.size() ).update< vertex >( [ & ]( vertex * const dst, size_t const ) {
            std::copy( vertices.begin(), vertices.end(), dst );
        } );
        _mesh = gfx::geometry_object_t(
            "ssdo.geometry", gfx::primitive_type::triangles, std::move( vb ) );

        gfx::msl_object_t scene( "ssdo.scene" );
        scene.add( gfx::msl_api_type::msl_4_0, R"(
            config ssdo.scene
            {
                vertex_shader
                {
                    in vec3_t pos : position ;
                    in vec3_t nrm : normal ;
                    in vec3_t tint : color0 ;
                    mat4_t view : view ;
                    mat4_t proj : projection ;
                    out vec4_t pos : position ;
                    out vec3_t nrm : normal ;
                    out vec3_t tint : color0 ;

                    void main()
                    {
                        out.pos = proj * view * vec4_t( in.pos, 1.0 ) ;
                        out.nrm = ( view * vec4_t( in.nrm, 0.0 ) ).xyz ;
                        out.tint = in.tint ;
                    }
                }
                pixel_shader
                {
                    in vec3_t nrm : normal ;
                    in vec3_t tint : color0 ;
                    out vec4_t hdr : color0 ;
                    out vec4_t normals : color1 ;

                    void main()
                    {
                        out.hdr = vec4_t( in.tint, 1.0 ) ;
                        out.normals = vec4_t( normalize( in.nrm ) * 0.5 + 0.5, 1.0 ) ;
                    }
                }
            } )" );
        scene.link_geometry( _mesh.name() );

        auto vars = motor::shared( gfx::variable_set_t() );
        vars->data_variable< mat4_t >( "view" )->set( _camera.get_view_matrix() );
        vars->data_variable< mat4_t >( "proj" )->set( _camera.get_proj_matrix() );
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
        float_t const a = angle_t::degree_to_radian( _settings.azimuth );
        float_t const e = angle_t::degree_to_radian( _settings.elevation );
        float_t const h = std::cos( e );
        vec4_t const toward_light( h * std::sin( a ), std::sin( e ), h * std::cos( a ), 0.0f );

        // Ignore camera translation and use the same space as the normal attachment.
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
        set( "bounce", _settings.bounce );
        inputs->borrow_by_cast< int_slot_t >( "debug_view" )->set_value( this_t::debug_view() );
        using direction_slot_t = motor::wire::input_slot< vec3_t >;
        inputs->borrow_by_cast< direction_slot_t >( "light_direction" )
            ->set_value( this_t::light_direction() );
    }

    void_t on_graphics( motor::application::app::graphics_data_in_t gd ) noexcept override
    {
        if( _settings.animate && _settings.mode == 2 )
        {
            _settings.azimuth =
                std::fmod( _settings.azimuth + 180.0f + gd.sec_dt * 30.0f, 360.0f ) - 180.0f;
        }

        // Frame the scene to the right of the controls throughout the orbit.
        float_t const a = angle_t::degree_to_radian( _settings.angle );
        vec3_t const right( std::cos( a ), 0, -std::sin( a ) );
        vec3_t const offset = right * 1.33f;
        vec3_t const eye( 7.55f * std::sin( a ), _settings.eye_height, 7.55f * std::cos( a ) );
        _camera.look_at( eye - offset, { 0, 1, 0 }, vec3_t( 0, 1.3f, 0 ) - offset );

        _scene->borrow_variable_set( 0 ).vs->data_variable< mat4_t >( "view" )->set(
            _camera.get_view_matrix() );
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
        ImGui::SetNextWindowPos( ImVec2( 16, 16 ), ImGuiCond_FirstUseEver );
        ImGui::SetNextWindowSize( ImVec2( 324, 0 ), ImGuiCond_Once );
        if( ImGui::Begin( "Directional occlusion" ) )
        {
            ImGui::PushItemWidth( -124.0f );
            ImGui::RadioButton( "Off", &_settings.mode, 0 );
            ImGui::SameLine();
            ImGui::RadioButton( "SSAO", &_settings.mode, 1 );
            ImGui::SameLine();
            ImGui::RadioButton( "SSDO", &_settings.mode, 2 );
            ImGui::SameLine();
            if( ImGui::Button( "Reset" ) ) _settings = settings{};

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

            ImGui::SeparatorText( "SSDO light" );
            ImGui::BeginDisabled( _settings.mode != 2 );
            slider( "Azimuth", _settings.azimuth, -180.0f, 180.0f, "%.0f deg" );
            slider( "Elevation", _settings.elevation, 0.0f, 90.0f, "%.0f deg" );
            slider( "Directionality", _settings.directionality, 0.0f, 1.0f );
            slider( "Bounce", _settings.bounce, 0.0f, 4.0f );
            ImGui::Checkbox( "Rotate light", &_settings.animate );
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
            slider( "Orbit", _settings.angle, -25.0f, 45.0f, "%.0f deg" );
            slider( "Eye height", _settings.eye_height, 1.0f, 7.0f );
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
