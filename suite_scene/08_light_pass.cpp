// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include "scene_geometry.hpp"
#include "scene_objects.hpp"

#include <motor/platform/global.h>
#include <motor/gfx/camera/generic_camera.h>
#include <motor/gfx/manager/msl_manager.h>
#include <motor/math/utility/angle.hpp>

#include <motor/scene/visitor/graphics/add_msl_to_set_visitor.hpp>
#include <motor/scene/visitor/graphics/render_visitor.h>
#include <motor/scene/visitor/trafo_visitor.h>
#include <motor/scene/visitor/variable_update_visitor.hpp>

#include <motor/scene/component/light_component.hpp>
#include <motor/scene/visitor/graphics/light_pass_render_visitor.h>
#include <motor/scene/visitor/light_collector_visitor.hpp>

#include <imgui.h>

using namespace motor::core::types;

namespace
{

class test_app : public motor::application::app
{
    static constexpr size_t base_pass = 0;
    static constexpr size_t light_pass = 1;

    motor::graphics::state_object_t _base{ "Base color" };
    motor::graphics::state_object_t _light{ "Additive lighting" };

    motor::graphics::geometry_object_t _cube;
    motor::graphics::geometry_object_t _tetra;

    motor::scene::node_mtr_t _root = nullptr;
    motor::gfx::msl_manager_mtr_t _shaders = nullptr;

    motor::gfx::generic_camera_t _camera{ 800.0f, 600.0f, 1.0f, 1000.0f };
    bool_t _scene_lights = true;
    bool_t _left = false;
    bool_t _right = false;

    void_t init_states( void_t )
    {
        motor::graphics::render_state_sets_t base;
        base.depth_s.do_change = true;
        base.depth_s.ss.do_activate = true;
        base.depth_s.ss.do_depth_write = true;
        base.polygon_s.do_change = true;
        base.polygon_s.ss.do_activate = true;
        base.polygon_s.ss.ff = motor::graphics::front_face::clock_wise;
        base.polygon_s.ss.cm = motor::graphics::cull_mode::back;

        base.clear_s.do_change = true;
        base.clear_s.ss.do_activate = true;
        base.clear_s.ss.do_color_clear = true;
        base.clear_s.ss.do_depth_clear = true;
        base.clear_s.ss.clear_color = motor::math::vec4f_t( 0.1f, 0.2f, 0.1f, 1.0f );
        _base.add_render_state_set( base );

        // Preserve the depth buffer from the base pass for every light.
        motor::graphics::render_state_sets_t light;
        light.depth_s.do_change = true;
        light.depth_s.ss.do_activate = true;
        light.depth_s.ss.do_depth_write = false;
        light.depth_s.ss.compare_funk = motor::graphics::depth_compare::less_equal;

        light.blend_s.do_change = true;
        light.blend_s.ss.do_activate = true;
        light.blend_s.ss.blend_func = motor::graphics::blend_function::add;
        light.blend_s.ss.src_blend_factor = motor::graphics::blend_factor::src_alpha;
        light.blend_s.ss.dst_blend_factor = motor::graphics::blend_factor::one;
        _light.add_render_state_set( light );
    }

    void_t init_shaders( void_t )
    {
        motor::string_t const base_shader = R"(
            config base_color_pass
            {
                vertex_shader
                {
                    mat4_t proj : projection ;
                    mat4_t view : view ;
                    mat4_t world : world ;

                    in vec3_t pos : position ;
                    out vec4_t pos : position ;

                    void main()
                    {
                        vec4_t world_pos = world * vec4_t( in.pos * 10.0, 1.0 ) ;
                        out.pos = proj * view * world_pos ;
                    }
                }

                pixel_shader
                {
                    vec4_t color ;
                    out vec4_t color0 : color0 ;

                    void main()
                    {
                        out.color0 = color ;
                    }
                }
            })";

        motor::string_t const light_shader = R"(
            config light_pass
            {
                vertex_shader
                {
                    mat4_t proj : projection ;
                    mat4_t view : view ;
                    mat4_t world : world ;

                    vec3_t light_pos : light_position ;
                    vec3_t light_dir : light_direction ;
                    bool_t is_point_light(true) ;

                    in vec3_t pos : position ;
                    in vec3_t nrm : normal ;
                    out vec4_t pos : position ;
                    out vec3_t nrm : normal ;
                    out vec3_t to_light ;

                    void main()
                    {
                        vec4_t world_pos = world * vec4_t( in.pos * 10.0, 1.0 ) ;
                        out.pos = proj * view * world_pos ;
                        out.nrm = (world * vec4_t( in.nrm, 0.0 )).xyz ;

                        if( is_point_light ) out.to_light = light_pos - world_pos.xyz ;
                        else out.to_light = -light_dir ;
                    }
                }

                pixel_shader
                {
                    in vec3_t nrm : normal ;
                    in vec3_t to_light ;
                    out vec4_t color0 : color0 ;

                    void main()
                    {
                        float_t light = max( 0.0, dot( normalize( in.nrm ), normalize( in.to_light ) ) ) ;
                        out.color0 = vec4_t( light, light, light, light ) ;
                    }
                }
            })";

        _shaders =
            motor::shared( motor::gfx::msl_manager_t( motor::shared( motor::io::database_t() ) ) );
        _shaders->register_funk(
            [ this ]( motor::string_in_t shader_name, motor::graphics::msl_object_mtr_t const msl )
        {
            if( shader_name == "base_color_pass" )
            {
                motor::scene::add_msl_to_set_visitor_t add_base( base_pass, motor::share( msl ),
                    []( motor::string_in_t name,
                        motor::graphics::variable_set_mtr_t const variables )
                {
                    auto * const value =
                        variables->data_variable< motor::math::vec4f_t >( "color" );
                    value->set( scene_objects::color( name, 0.5f ) );
                } );

                motor::scene::node_t::traverser( _root ).apply( &add_base );
            }
            else if( shader_name == "light_pass" )
            {
                motor::scene::add_msl_to_set_visitor_t add_light( light_pass, motor::share( msl ) );
                motor::scene::node_t::traverser( _root ).apply( &add_light );
            }
        } );

        _shaders->add( "base_color_pass", base_shader );
        _shaders->add( "light_pass", light_shader );
    }

    void_t on_init( void_t ) noexcept override
    {
        motor::application::window_info_t wi;
        wi.window_name = "Additive light passes";
        wi.w = 800;
        wi.h = 600;
        wi.gen = motor::application::graphics_generation::gen4_auto;

        send_window_message( create_window( wi ), []( window_view & window )
        {
            window.send_message( motor::application::show_message( { true } ) );
            window.send_message( motor::application::vsync_message_t( { true } ) );
        } );

        _camera.perspective_fov( motor::math::angle< float_t >::degree_to_radian( 45.0f ) );
        _camera.look_at( motor::math::vec3f_t( 0.0f, 0.0f, 80.0f ),
            motor::math::vec3f_t( 0.0f, 1.0f, 0.0f ), motor::math::vec3f_t( 0.0f ) );

        _cube = scene_geometry::make_cube();
        _tetra = scene_geometry::make_tetra();

        motor::scene::logic_group_t root;
        scene_objects::add_object(
            root, "Blue cube", "cube", motor::math::vec3f_t( -10.0f, 0.0f, 0.0f ) );
        scene_objects::add_object(
            root, "Red tetrahedron", "tetra", motor::math::vec3f_t( 10.0f, 0.0f, 0.0f ) );
        scene_objects::add_object(
            root, "Green tetrahedron", "tetra", motor::math::vec3f_t( 10.0f, 0.0f, -50.0f ) );

        motor::scene::light_component_t lights;
        lights.add_light( motor::shared( motor::gfx::point_light_t( 10.0f,
            motor::math::vec3f_t( 1.0f, 0.0f, 0.0f ), motor::math::vec3f_t( 0.0f ), 10.0f ) ) );
        root.add_component( motor::shared( std::move( lights ) ) );
        _root = motor::shared( std::move( root ) );

        init_states();
        init_shaders();
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t sv ) noexcept override
    {
        if( sv.close_changed )
        {
            close();
        }

        if( sv.resize_changed && sv.resize_msg.w && sv.resize_msg.h )
        {
            float_t const w = float_t( sv.resize_msg.w );
            float_t const h = float_t( sv.resize_msg.h );

            _camera.set_sensor_dims( w, h );
            _camera.perspective_fov();
        }
    }

    void_t on_update( update_data_in_t ) noexcept override
    {
        _shaders->on_update();

        motor::scene::variable_update_visitor_t variables;
        motor::scene::node_t::traverser( _root ).apply( &variables );

        motor::scene::trafo_visitor_t transforms;
        motor::scene::node_t::traverser( _root ).apply( &transforms );
    }

    void_t on_first_frame( window_id_t const, motor::graphics::gen4::frontend_ptr_t const fe,
        render_data_in_t ) noexcept override
    {
        fe->configure< motor::graphics::state_object_t >( &_base );
        fe->configure< motor::graphics::state_object_t >( &_light );
        fe->configure< motor::graphics::geometry_object_t >( &_cube );
        fe->configure< motor::graphics::geometry_object_t >( &_tetra );

        _shaders->on_render_init( fe );
    }

    void_t on_render( window_id_t const, motor::graphics::gen4::frontend_ptr_t const fe,
        render_data_in_t ) noexcept override
    {
        _shaders->on_render( fe );

        fe->push( &_base );
        motor::scene::render_visitor_t base( base_pass, 0, fe, &_camera );
        motor::scene::node_t::traverser( _root ).apply( &base );

        fe->push( &_light );
        size_t render_id = 1;
        auto const render_light = [ & ]( motor::gfx::light_mtr_t const light )
        {
            motor::scene::light_pass_render_visitor_t pass(
                light_pass, render_id++, fe, &_camera, light );
            motor::scene::node_t::traverser( _root ).apply( &pass );
        };

        if( _scene_lights )
        {
            motor::scene::light_collector_visitor_t lights;
            motor::scene::node_t::traverser( _root ).apply( &lights );
            lights.for_each_light( [ & ]( size_t const, motor::gfx::light_mtr_t const light )
            {
                render_light( light );
                return true;
            } );
        }

        if( _left )
        {
            motor::gfx::directional_light_t left( motor::math::vec3f_t( 1.0f, -1.0f, 1.0f ) );
            render_light( &left );
        }

        if( _right )
        {
            motor::gfx::directional_light_t right( motor::math::vec3f_t( -1.0f, -1.0f, 1.0f ) );
            render_light( &right );
        }

        fe->pop( motor::graphics::gen4::backend::pop_type::render_state );
        fe->pop( motor::graphics::gen4::backend::pop_type::render_state );
    }

    bool_t on_tool( window_id_t const, tool_data_ref_t ) noexcept override
    {
        if( ImGui::Begin( "Light passes" ) )
        {
            ImGui::Checkbox( "Scene point light", &_scene_lights );
            ImGui::Checkbox( "Directional from left", &_left );
            ImGui::Checkbox( "Directional from right", &_right );
        }
        ImGui::End();
        return true;
    }

    void_t on_frame_done( void_t ) noexcept override
    {
        _shaders->on_frame_done();
    }

    void_t on_last_frame( window_id_t const, motor::graphics::gen4::frontend_ptr_t const fe,
        render_data_in_t ) noexcept override
    {
        _shaders->on_render_release( fe );

        fe->release< motor::graphics::geometry_object_t >( &_cube );
        fe->release< motor::graphics::geometry_object_t >( &_tetra );
        fe->release< motor::graphics::state_object_t >( &_light );
        fe->release< motor::graphics::state_object_t >( &_base );
    }

    void_t on_shutdown( void_t ) noexcept override
    {
        motor::release( motor::move( _shaders ) );
        motor::release( motor::move( _root ) );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< test_app >();
}
