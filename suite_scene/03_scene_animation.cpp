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

#include <motor/math/utility/constants.hpp>
#include <motor/wire/release.hpp>
#include <motor/wire/variables/trafo_variables.hpp>
#include <cmath>

using namespace motor::core::types;

namespace
{
namespace graphics = motor::graphics;
namespace scene = motor::scene;

using frontend_t = graphics::gen4::frontend_ptr_t;
using vec3_t = motor::math::vec3f_t;
using trafo_t = motor::math::m3d::trafof_t;
using transform_slot = motor::wire::output_slot< trafo_t >;

class animation_app : public motor::application::app
{
    scene::logic_group_mtr_t _root = nullptr;
    graphics::geometry_object_t _cube;
    graphics::msl_object_mtr_t _shader = nullptr;
    motor::gfx::generic_camera_t _camera;

    float_t _elapsed = 0.0f;
    motor::wire::output_slot< float_t > * _time = nullptr;
    transform_slot * _group_transform = nullptr;
    transform_slot * _left_transform = nullptr;

    motor::wire::vec3fv_t _position{ "position", vec3_t( 50.0f, 0.0f, 0.0f ) };
    motor::wire::trafo3fv_t _right_transform{ "trafo", trafo_t() };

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
                    vec3_t light_dir ;
                    float_t time ;

                    in vec3_t nrm : normal ;
                    out vec4_t color0 : color0 ;

                    void main()
                    {
                        float_t light = dot( normalize( in.nrm ), normalize( light_dir ) ) ;
                        out.color0 = vec4_t( light * time, light, light, 1.0 ) ;
                    }
                }
            }
        )" );
        _shader->link_geometry( _cube.name() );
    }

    void_t add_cube( size_t const index, motor::core::mtr_safe< transform_slot > transform )
    {
        auto cube = motor::shared( scene::logic_leaf_t() );
        auto placement = motor::shared( scene::trafo3d_component_t() );
        placement->borrow_trafo_is()->connect( motor::move( transform ) );
        cube->add_component( motor::move( placement ) );

        auto material = motor::shared( scene::msl_component_t( motor::share( _shader ), index ) );
        auto & inputs = material->borrow_shader_inputs();
        inputs.add(
            "light_dir", motor::shared( motor::wire::input_slot( vec3_t( 1.0f, 1.0f, -0.5f ) ) ) );

        // Both shaders receive the same time signal.
        auto time = motor::shared( motor::wire::input_slot( 0.0f ) );
        time->connect( motor::share( _time ) );
        inputs.add( "time", motor::move( time ) );

        cube->add_component(
            motor::shared( scene::msl_set_component_t( 0, motor::move( material ) ) ) );
        _root->add_child( motor::move( cube ) );
    }

    void_t on_init( void_t ) noexcept override
    {
        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "Scene - Animated wire slots";
        create_window( window );

        _camera.make_perspective_fov( 800.0f, 600.0f,
            motor::math::angle< float_t >::degree_to_radian( 30.0f ), 1.0f, 500.0f );
        _camera.look_at(
            vec3_t( 0.0f, 0.0f, -400.0f ), vec3_t( 0.0f, 1.0f, 0.0f ), vec3_t( 0.0f ) );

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

        _time = motor::shared( motor::wire::output_slot< float_t >( 0.0f ) );
        _group_transform = motor::shared( transform_slot() );
        _left_transform = motor::shared( transform_slot() );

        auto group = motor::shared( scene::trafo3d_component_t() );
        group->borrow_trafo_is()->connect( motor::share( _group_transform ) );
        _root->add_component( motor::move( group ) );

        // The first cube receives a complete transform. The second uses just a position input.
        add_cube( 0, motor::share( _left_transform ) );
        _right_transform.inputs().connect( "trafo.position", _position.get_os() );
        add_cube( 1, _right_transform.get_value_os() );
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

    void_t on_graphics( graphics_data_in_t data ) noexcept override
    {
        // The slowest animation repeats every 20 seconds. Derive each pose from elapsed time.
        _elapsed = std::fmod( _elapsed + data.sec_dt, 20.0f );
        float_t const phase = _elapsed * motor::math::constants< float_t >::pix2();
        float_t const offset = 10.0f * std::sin( phase );
        float_t const scale = 2.0f - std::abs( _elapsed * 0.1f - 1.0f );

        _time->set_and_exchange( std::fmod( _elapsed, 2.0f ) * 0.5f );
        _group_transform->set_and_exchange(
            trafo_t::rotation_by_euler( vec3_t( 1.0f, phase * 0.25f, 0.0f ) ) );

        _left_transform->set_and_exchange( trafo_t(
            vec3_t( scale ), vec3_t( 0.0f, 1.0f, 0.0f ), vec3_t( -50.0f, 30.0f + offset, 0.0f ) ) );

        _position.set_value( vec3_t( 50.0f + offset, 0.0f, 0.0f ) );
        _position.update();
        _right_transform.update();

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
        motor::wire::release( motor::move( _time ) );
        motor::wire::release( motor::move( _group_transform ) );
        motor::wire::release( motor::move( _left_transform ) );

        motor::release( motor::move( _root ) );
        motor::release( motor::move( _shader ) );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< animation_app >();
}
