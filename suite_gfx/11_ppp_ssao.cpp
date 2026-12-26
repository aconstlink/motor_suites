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
    using mat4_t = motor::math::mat4f_t;
    using vec4_t = motor::math::vec4f_t;
    using angle_t = motor::math::angle< float_t >;

    static constexpr uint_t width = 1280;
    static constexpr uint_t height = 720;
    motor::gfx::hdr_postprocess_pipeline_t _pipe{ width, height };
    motor::wire::inputs_ptr_t _ssao_inputs = nullptr; // borrowed from _pipe
    gfx::geometry_object_t _mesh;
    gfx::msl_object_mtr_t _scene = nullptr;
    size_t _cube_end = 0, _walls_end = 0, _spheres_begin = 0, _mesh_end = 0;
    motor::gfx::generic_camera_t _camera;

    struct settings
    {
        bool_t ssao = true;
        int_t view = 0;
        bool_t normal_guided = true;
        float_t normal_power = 8.0f;
        bool_t rotate = true;
        bool_t blur = true;
        int_t blur_radius = 4;
        float_t depth_threshold = 0.15f;
        bool_t fxaa = true;
        bool_t walls = true;
        bool_t spheres = true;
        float_t radius = 0.75f;
        float_t bias = 0.05f;
        float_t strength = 2.5f;
        float_t lift = 0.0f;
        float_t angle = 24.0f;
        float_t elevation = 4.0f;

        bool_t use_blur( void_t ) const noexcept
        {
            return view == 2 || ( view == 0 && blur );
        }
    } _settings;

    void_t on_init( void_t ) noexcept override
    {
        motor::application::window_info_t wi;
        wi.window_name = "11 | Screen-space ambient occlusion";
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
            width, height, angle_t::degree_to_radian( 43.0f ), 0.1f, 50.0f );
        this_t::init_scene();
        _pipe.init();
        _pipe.on_resize_window( width, height );
        _pipe.set_bloom_enabled( false );
        _ssao_inputs = _pipe.inputs().at( "ssao" );

        // Color, view-space normals and depth share a single pass.
        _pipe.borrow_zpre_states()->access_render_state( 0,
            []( motor::graphics::render_state_sets_ref_t ss )
        {
            ss.clear_s.ss.do_color_clear = true;
            ss.clear_s.ss.clear_color = vec4_t( 1.0f, 1.0f, 1.0f, 0.0f );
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
            _pipe.on_resize_window( uint_t( sv.resize_msg.w ), uint_t( sv.resize_msg.h ) );
    }

    struct vertex
    {
        vec3_t pos, normal, color;
    };

    static void_t box( motor::vector< vertex > & vertices, vec3_t const & lo, vec3_t const & hi,
        vec3_t const & color ) noexcept
    {
        auto const face = [ & ](
                              vec3_t a, vec3_t b, vec3_t c, vec3_t d, vec3_t normal, float_t light )
        {
            for( auto const & p : { a, b, c, a, c, d } )
                vertices.push_back( { p, normal, color * light } );
        };
        vec3_t const x( hi.x() - lo.x(), 0, 0 );
        vec3_t const y( 0, hi.y() - lo.y(), 0 );
        vec3_t const z( 0, 0, hi.z() - lo.z() );

        face( lo + y, hi - x, hi, hi - z, { 0, 1, 0 }, 1.0f );
        face( lo, lo + x, hi - y, lo + z, { 0, -1, 0 }, 0.4f );
        face( lo + z, hi - y, hi, hi - x, { 0, 0, 1 }, 0.75f );
        face( lo, lo + y, hi - z, lo + x, { 0, 0, -1 }, 0.55f );
        face( lo + x, hi - z, hi, hi - y, { 1, 0, 0 }, 0.5f );
        face( lo, lo + z, hi - x, lo + y, { -1, 0, 0 }, 0.85f );
    }

    static void_t sphere( motor::vector< vertex > & vertices, vec3_t const & center, float_t radius,
        vec3_t const & color ) noexcept
    {
        constexpr uint_t rings = 40, slices = 80;
        auto const point = [ & ]( uint_t ring, uint_t slice ) -> vertex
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
        vec3_t const plaster( 5.0f, 4.8f, 4.4f );
        vec3_t const stone( 3.4f, 3.8f, 4.3f );
        vec3_t const teal( 0.45f, 3.5f, 3.2f );
        vec3_t const clay( 7.0f, 1.7f, 0.6f );

        // Draw the movable cube separately so the vertex buffer stays static.
        this_t::box( vertices, { -0.8f, 0, 0.3f }, { 0.55f, 1.35f, 1.65f }, clay );
        _cube_end = vertices.size();

        // Optional geometry brackets the static scene so both switches share one draw.
        this_t::box( vertices, { -4, 0, -3.2f }, { 7, 5, -3 }, plaster );
        this_t::box( vertices, { -4.2f, 0, -3 }, { -4, 5, 5 }, stone );
        _walls_end = vertices.size();

        this_t::box( vertices, { -9, -0.2f, -6 }, { 9, 0, 8 }, plaster );

        // Repeated inside corners, a narrow gap under a bench, and a movable contact.
        for( int_t i = 0; i < 5; ++i )
        {
            float_t const z = -0.55f * i;
            this_t::box(
                vertices, { -3.5f, 0, z - 0.55f }, { -1.35f, 0.38f * ( i + 1 ), z }, stone );
        }
        for( float_t const x : { 0.1f, 2.4f } )
            this_t::box( vertices, { x, 0, -1.9f }, { x + 0.28f, 0.95f, -0.65f }, teal );
        this_t::box( vertices, { -0.15f, 0.95f, -2.0f }, { 2.93f, 1.2f, -0.55f }, teal );
        this_t::box( vertices, { 1.55f, 1.2f, -1.65f }, { 2.3f, 1.95f, -0.9f }, plaster );

        _spheres_begin = vertices.size();
        this_t::sphere( vertices, { -1.42f, 0.54f, 1.56f }, 0.54f, teal );
        this_t::sphere( vertices, { 0.9f, 1.74f, -1.26f }, 0.54f, clay );

        // Both spheres touch the floor and each other.
        this_t::sphere( vertices, { 1.56f, 0.64f, 1.32f }, 0.64f, plaster );
        this_t::sphere( vertices, { 2.52f, 0.36f, 1.32f }, 0.36f, teal );
        _mesh_end = vertices.size();

        gfx::vertex_buffer_t vb;
        for( auto attribute : { gfx::vertex_attribute::position, gfx::vertex_attribute::normal,
                 gfx::vertex_attribute::color0 } )
            vb.add_layout_element( attribute, gfx::type::tfloat, gfx::type_struct::vec3 );
        vb.resize( vertices.size() ).update< vertex >( [ & ]( vertex * dst, size_t ) {
            std::copy( vertices.begin(), vertices.end(), dst );
        } );
        _mesh = gfx::geometry_object_t(
            "ssao.geometry", gfx::primitive_type::triangles, std::move( vb ) );

        gfx::msl_object_t scene( "ssao.scene" );
        scene.add( gfx::msl_api_type::msl_4_0, R"(
            config ssao.scene
            {
                vertex_shader
                {
                    in vec3_t pos : position ;
                    in vec3_t nrm : normal ;
                    in vec3_t tint : color0 ;
                    mat4_t view : view ;
                    mat4_t proj : projection ;
                    float_t lift ;
                    out vec4_t pos : position ;
                    out vec3_t nrm : normal ;
                    out vec3_t tint : color0 ;

                    void main()
                    {
                        vec3_t p = in.pos + vec3_t( 0.0, lift, 0.0 ) ;
                        out.pos = proj * view * vec4_t( p, 1.0 ) ;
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
        for( size_t i = 0; i < 2; ++i )
        {
            auto vars = motor::shared( gfx::variable_set_t() );
            vars->data_variable< mat4_t >( "view" )->set( _camera.get_view_matrix() );
            vars->data_variable< mat4_t >( "proj" )->set( _camera.get_proj_matrix() );
            vars->data_variable< float_t >( "lift" )->set( 0.0f );
            scene.add_variable_set( motor::move( vars ) );
        }
        _scene = motor::shared( std::move( scene ) );
    }

    void_t on_graphics( motor::application::app::graphics_data_in_t ) noexcept override
    {
        float_t const a = angle_t::degree_to_radian( _settings.angle );
        _camera.look_at( { 7.0f * std::sin( a ), _settings.elevation, 7.0f * std::cos( a ) },
            { 0, 1, 0 }, { -0.5f, 0.85f, -0.3f } );

        _pipe.set_ssao( _settings.ssao && _settings.view != 3, _camera.get_proj_matrix() );
        if( _settings.view != 0 )
            _pipe.set_map_to_screen_texture_temp( _settings.view == 3
                                                      ? _pipe.borrow_hdr_fb( 0 )->name() + ".1"
                                                      : "gfx.postprocess.fb.full.hdr.3.0" );
        _pipe.set_fxaa_enabled( _settings.fxaa && _settings.view == 0 );

        auto const set_float = [ this ]( char_cptr_t name, float_t value )
        {
            _ssao_inputs->borrow_by_cast< motor::wire::is_float_t >( name )->set_value( value );
        };
        set_float( "radius", _settings.radius );
        set_float( "bias", _settings.bias );
        set_float( "strength", _settings.strength );
        set_float( "rotate_samples", _settings.rotate ? 1.0f : 0.0f );
        set_float( "depth_threshold", _settings.depth_threshold );
        set_float( "normal_power", _settings.normal_power );

        using int_slot_t = motor::wire::input_slot< int_t >;
        _ssao_inputs->borrow_by_cast< int_slot_t >( "normal_guided" )
            ->set_value( _settings.normal_guided ? 1 : 0 );
        _ssao_inputs->borrow_by_cast< int_slot_t >( "blur_radius" )
            ->set_value( _settings.use_blur() ? _settings.blur_radius : 0 );
        _ssao_inputs->borrow_by_cast< int_slot_t >( "ao_only" )
            ->set_value( _settings.view != 0 ? 1 : 0 );

        for( auto & set : _scene->borrow_variable_sets() )
            set.vs->data_variable< mat4_t >( "view" )->set( _camera.get_view_matrix() );
        _scene->borrow_variable_set( 0 ).vs->data_variable< float_t >( "lift" )->set(
            _settings.lift );
    }

    void_t on_first_frame( window_id_t const, motor::graphics::gen4::frontend_ptr_t fe,
        motor::application::app::render_data_in_t ) noexcept override
    {
        _pipe.init_render( fe );
        fe->configure< gfx::geometry_object_t >( &_mesh );
        fe->configure< gfx::msl_object_t >( _scene );
    }

    void_t on_render( window_id_t const, motor::graphics::gen4::frontend_ptr_t fe,
        motor::application::app::render_data_in_t ) noexcept override
    {
        using status_t = motor::gfx::postprocess_status_t;
        if( status_t::from_state( fe->decode( _scene ), "scene" ).state !=
            status_t::state_type::ready )
            return;

        fe->use( _pipe.borrow_hdr_fb( 0 ) );
        fe->push( _pipe.borrow_zpre_states() );
        gfx::gen4::backend::render_detail det;
        det.num_elems = _cube_end;
        fe->render( _scene, det );
        det.varset = 1;
        det.start = _settings.walls ? _cube_end : _walls_end;
        det.num_elems = ( _settings.spheres ? _mesh_end : _spheres_begin ) - det.start;
        fe->render( _scene, det );
        fe->pop( motor::graphics::gen4::backend::pop_type::render_state );
        fe->unuse( motor::graphics::gen4::backend::unuse_type::framebuffer );
        _pipe.render( fe, _settings.view != 0 );
    }

    bool_t on_tool( window_id_t const, motor::application::app::tool_data_ref_t ) noexcept override
    {
        ImGui::SetNextWindowPos( ImVec2( 16, 16 ), ImGuiCond_FirstUseEver );
        ImGui::SetNextWindowSize( ImVec2( 310, 0 ), ImGuiCond_FirstUseEver );
        if( ImGui::Begin( "Ambient occlusion" ) )
        {
            ImGui::PushItemWidth( -125.0f );
            if( ImGui::Combo(
                    "View", &_settings.view, "Composite\0Raw AO\0Blurred AO\0View normals\0" ) )
            {
                if( _settings.view == 1 || _settings.view == 2 ) _settings.ssao = true;
            }
            ImGui::BeginDisabled( _settings.view == 3 );
            if( ImGui::Checkbox( "SSAO", &_settings.ssao ) && !_settings.ssao ) _settings.view = 0;
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled( _settings.view != 0 );
            ImGui::Checkbox( "FXAA", &_settings.fxaa );
            ImGui::EndDisabled();
            ImGui::Separator();

            ImGui::BeginDisabled( !_settings.ssao || _settings.view == 3 );
            ImGui::Checkbox( "Normal-guided SSAO", &_settings.normal_guided );
            ImGui::Checkbox( "Rotate samples (16)", &_settings.rotate );
            ImGui::SliderFloat( "Radius", &_settings.radius, 0.01f, 5.0f, "%.2f" );
            ImGui::SliderFloat( "Bias", &_settings.bias, 0.0f, 0.5f, "%.3f" );
            ImGui::SliderFloat( "Strength", &_settings.strength, 0.0f, 8.0f, "%.2f" );
            ImGui::Separator();

            bool_t blur = _settings.use_blur();
            ImGui::BeginDisabled( _settings.view != 0 );
            if( ImGui::Checkbox( "Bilateral blur", &blur ) ) _settings.blur = blur;
            ImGui::EndDisabled();
            ImGui::BeginDisabled( !blur );
            ImGui::SliderInt( "Blur radius", &_settings.blur_radius, 1, 8, "%d px",
                ImGuiSliderFlags_AlwaysClamp );
            ImGui::SliderFloat( "Depth threshold", &_settings.depth_threshold, 0.001f, 1.0f, "%.3f",
                ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_Logarithmic );
            ImGui::BeginDisabled( !_settings.normal_guided );
            ImGui::SliderFloat( "Normal power", &_settings.normal_power, 0.0f, 64.0f, "%.1f",
                ImGuiSliderFlags_AlwaysClamp );
            ImGui::EndDisabled();
            ImGui::EndDisabled();
            ImGui::EndDisabled();
            ImGui::Separator();

            ImGui::SliderFloat( "Cube lift", &_settings.lift, 0.0f, 2.0f, "%.2f" );
            ImGui::SliderFloat( "Orbit", &_settings.angle, -25.0f, 65.0f, "%.0f deg" );
            ImGui::SliderFloat( "Eye height", &_settings.elevation, 1.0f, 7.0f, "%.2f" );
            ImGui::Checkbox( "Walls", &_settings.walls );
            ImGui::SameLine();
            ImGui::Checkbox( "Spheres", &_settings.spheres );
            ImGui::SameLine();
            if( ImGui::Button( "Reset" ) ) _settings = settings{};
            ImGui::PopItemWidth();
        }
        ImGui::End();
        return true;
    }

    void_t on_last_frame( window_id_t const, motor::graphics::gen4::frontend_ptr_t fe,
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
