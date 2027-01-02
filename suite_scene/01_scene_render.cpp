// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include "scene_geometry.hpp"

#include <motor/platform/global.h>
#include <motor/gfx/camera/generic_camera.h>
#include <motor/math/utility/angle.hpp>

#include <motor/scene/component/graphics/msl_set_component.hpp>
#include <motor/scene/component/graphics/render_settings_component.hpp>
#include <motor/scene/component/trafo3d_component.h>
#include <motor/scene/node/logic_group.h>
#include <motor/scene/node/logic_leaf.h>
#include <motor/scene/visitor/graphics/render_visitor.h>
#include <motor/scene/visitor/trafo_visitor.h>
#include <motor/scene/visitor/variable_update_visitor.hpp>

using namespace motor::core::types;

namespace
{
namespace graphics = motor::graphics;
namespace scene = motor::scene;

using frontend_t = graphics::gen4::frontend_ptr_t;
using vec3_t = motor::math::vec3f_t;
using trafo_t = motor::math::m3d::trafof_t;

class render_app : public motor::application::app
{
    scene::logic_group_mtr_t _root = nullptr;
    graphics::geometry_object_t _cube;
    graphics::msl_object_mtr_t _shader = nullptr;
    motor::gfx::generic_camera_t _camera;

    void_t init_shader( void_t )
    {
        _shader = motor::shared( graphics::msl_object_t( "scene" ) );
        _shader->add( graphics::msl_api_type::msl_4_0, R"(
            config just_render
            {
                vertex_shader
                {
                    mat4_t proj : projection ;
                    mat4_t view : view ;
                    mat4_t world : world ;

                    in vec3_t pos : position ;
                    in vec3_t nrm : normal ;

                    out vec4_t pos : position ;
                    out vec3_t nrm : normal ;

                    void main()
                    {
                        out.pos = proj * view * world * vec4_t( in.pos * 10.0, 1.0 ) ;
                        out.nrm = normalize( world * vec4_t( in.nrm, 0.0 ) ).xyz ;
                    }
                }

                pixel_shader
                {
                    vec4_t color ;

                    in vec3_t nrm : normal ;
                    out vec4_t color0 : color0 ;

                    void main()
                    {
                        float_t light = dot( normalize( in.nrm ), normalize( vec3_t( 1.0, 1.0, 0.5 ) ) ) ;
                        out.color0 = vec4_t( light, light, light, 1.0 ) ' color ;
                    }
                }
            }
        )" );
        _shader->link_geometry( _cube.name() );
    }

    void_t add_cube( vec3_t const & position, motor::math::vec4f_cref_t color )
    {
        auto variables = motor::shared( graphics::variable_set_t() );
        variables->data_variable< motor::math::vec4f_t >( "color" )->set( color );
        auto const index = _shader->add_variable_set( motor::move( variables ) );

        auto cube = motor::shared( scene::logic_leaf_t() );
        cube->add_component(
            motor::shared( scene::trafo3d_component_t( trafo_t::translation( position ) ) ) );

        auto material = motor::shared( scene::msl_component_t( motor::share( _shader ), index ) );
        cube->add_component(
            motor::shared( scene::msl_set_component_t( 0, motor::move( material ) ) ) );
        _root->add_child( motor::move( cube ) );
    }

    void_t on_init( void_t ) noexcept override
    {
        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "Scene - Two cubes";
        create_window( window );

        _camera.make_perspective_fov( 800.0f, 600.0f,
            motor::math::angle< float_t >::degree_to_radian( 45.0f ), 1.0f, 500.0f );
        _camera.look_at( vec3_t( 0.0f, 50.0f, 80.0f ), vec3_t( 0.0f, 1.0f, 0.0f ), vec3_t( 0.0f ) );

        _cube = scene_geometry::make_cube();
        init_shader();

        graphics::render_state_sets_t settings;
        settings.depth_s.do_change = true;
        settings.depth_s.ss.do_activate = true;
        settings.clear_s.do_change = true;
        settings.clear_s.ss.do_activate = true;
        settings.clear_s.ss.do_color_clear = true;
        settings.clear_s.ss.do_depth_clear = true;
        settings.clear_s.ss.clear_color = motor::math::vec4f_t( 0.5f, 0.9f, 0.5f, 1.0f );

        auto state = motor::shared( graphics::state_object_t( "scene_state" ) );
        state->add_render_state_set( settings );

        _root = motor::shared( scene::logic_group_t() );
        _root->add_component(
            motor::shared( scene::render_settings_component_t( motor::move( state ) ) ) );

        add_cube( vec3_t( -10.0f, 0.0f, 0.0f ), motor::math::vec4f_t( 0.0f, 0.0f, 1.0f, 1.0f ) );
        add_cube( vec3_t( 10.0f, 0.0f, 0.0f ), motor::math::vec4f_t( 1.0f, 0.0f, 0.0f, 1.0f ) );
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t events ) noexcept override
    {
        if( events.close_changed )
        {
            close();
        }

        if( events.resize_changed && events.resize_msg.w > 0 && events.resize_msg.h > 0 )
        {
            _camera.set_sensor_dims(
                float_t( events.resize_msg.w ), float_t( events.resize_msg.h ) );
            _camera.perspective_fov();
        }
    }

    void_t on_graphics( graphics_data_in_t ) noexcept override
    {
        scene::node_t::traverser tree( _root );
        scene::variable_update_visitor_t variables;
        tree.apply( &variables );

        scene::trafo_visitor_t transforms;
        tree.apply( &transforms );
    }

    void_t on_first_frame(
        window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        fe->configure< graphics::geometry_object_t >( &_cube );
        fe->configure< graphics::msl_object_t >( _shader );
    }

    void_t on_render( window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        scene::render_visitor_t render( fe, &_camera );
        scene::node_t::traverser( _root ).apply( &render );
    }

    void_t on_shutdown( void_t ) noexcept override
    {
        motor::release( motor::move( _root ) );
        motor::release( motor::move( _shader ) );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< render_app >();
}
