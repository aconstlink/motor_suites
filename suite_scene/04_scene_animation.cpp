// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include "scene_animation.hpp"
#include "scene_geometry.hpp"

#include <motor/gfx/camera/generic_camera.h>
#include <motor/math/spline/cubic_hermit_spline.hpp>
#include <motor/math/spline/linear_bezier_spline.hpp>
#include <motor/math/utility/angle.hpp>
#include <motor/platform/global.h>

#include <motor/scene/component/animation/animation_component.h>
#include <motor/scene/component/animation/animation_track.hpp>
#include <motor/scene/component/graphics/msl_set_component.hpp>
#include <motor/scene/component/graphics/render_settings_component.hpp>
#include <motor/scene/component/trafo3d_component.h>
#include <motor/scene/node/logic_group.h>
#include <motor/scene/node/logic_leaf.h>
#include <motor/scene/visitor/graphics/render_visitor.h>
#include <motor/scene/visitor/trafo_visitor.h>
#include <motor/scene/visitor/variable_update_visitor.hpp>

#include <motor/wire/kit/trafo3_composer.hpp>
#include <motor/wire/release.hpp>

#include <cmath>

using namespace motor::core::types;

namespace
{
class animation_app : public motor::application::app
{
    motor::gfx::generic_camera_t _camera;
    motor::graphics::geometry_object_t _cube;
    motor::scene::node_mtr_t _root = nullptr;

    motor::wire::time_node_mtr_t _time = nullptr;
    motor::wire::funk_node_mtr_t _done = nullptr;
    motor::concurrent::sync_object_t _pose_ready;
    float_t _seconds = 0.0f;

    void_t add_animation( motor::scene::logic_leaf_ref_t cube )
    {
        _time = motor::shared( motor::wire::time_node_t() );

        motor::scene::trafo3d_component_t transform;
        auto * const composer =
            transform.create_trafo_composer_and_borrow< motor::wire::trafo3f_composer_t >( "Cube" );
        transform.borrow_trafo_is()->connect( composer->ensure_and_get_os() );

        motor::scene::animation_component_t animation;

        // Both tracks read the same clock, but use different interpolation.
        {
            using spline_t = motor::math::linear_bezier_spline< motor::math::vec3f_t >;
            motor::math::keyframe_sequence< spline_t > scale;
            scale.insert( { 100, motor::math::vec3f_t( 3.0f, 1.0f, 1.0f ) } );
            scale.insert( { 500, motor::math::vec3f_t( 1.0f, 1.0f, 1.0f ) } );
            scale.insert( { 2500, motor::math::vec3f_t( 1.0f, 3.0f, 1.0f ) } );

            auto track = motor::shared(
                motor::scene::animation_track< spline_t >( std::move( scale ), "Scale" ) );
            track->borrow_is()->connect( _time->get_ms_os() );
            track->borrow_os()->connect( composer->ensure_and_get_scaling_is() );

            _time->then( track->get_node() )->then( motor::share( composer ) );
            animation.attach_controller( motor::move( track ) );
        }

        {
            using spline_t = motor::math::cubic_hermit_spline< motor::math::vec3f_t >;
            motor::math::keyframe_sequence< spline_t > position;
            position.insert( { 100, motor::math::vec3f_t( 0.0f, 20.0f, 0.0f ) } );
            position.insert( { 500, motor::math::vec3f_t( 40.0f, 0.0f, 0.0f ) } );
            position.insert( { 2500, motor::math::vec3f_t( -40.0f, 20.0f, 0.0f ) } );

            auto track = motor::shared(
                motor::scene::animation_track< spline_t >( std::move( position ), "Position" ) );
            track->borrow_is()->connect( _time->get_ms_os() );
            track->borrow_os()->connect( composer->ensure_and_get_position_is() );

            _time->then( track->get_node() )->then( motor::share( composer ) );
            animation.attach_controller( motor::move( track ) );
        }

        // The composer joins both tracks before the scene reads the new transform.
        _done = motor::shared( motor::wire::funk_node_t( "Pose ready",
            [ this ]( motor::wire::funk_node_ptr_t const ) { _pose_ready.set_and_signal(); } ) );
        composer->then( motor::share( _done ) );

        cube.add_component( motor::shared( std::move( transform ) ) );
        cube.add_component( motor::shared( std::move( animation ) ) );
    }

    static void_t add_shader( motor::scene::logic_leaf_ref_t cube )
    {
        motor::graphics::msl_object_t shader( "animated_cube" );
        shader.add( motor::graphics::msl_api_type::msl_4_0, R"(
            config animated_cube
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
                    in vec3_t nrm : normal ;
                    out vec4_t color : color0 ;

                    void main()
                    {
                        float_t light = 0.5 + 0.4 * dot( normalize( in.nrm ), normalize( vec3_t( 1.0, 1.0, 1.0 ) ) ) ;
                        out.color = vec4_t( 0.2 * light, 0.6 * light, light, 1.0 ) ;
                    }
                }
            })" );
        shader.link_geometry( "cube" );

        auto material = motor::shared(
            motor::scene::msl_component_t( motor::shared( std::move( shader ) ), 0 ) );
        cube.add_component(
            motor::shared( motor::scene::msl_set_component_t( 0, motor::move( material ) ) ) );
    }

    void_t on_init( void_t ) noexcept override
    {
        motor::application::window_info_t wi;
        wi.window_name = "Scene animation tracks";
        wi.w = 800;
        wi.h = 600;
        wi.gen = motor::application::graphics_generation::gen4_auto;
        send_window_message( create_window( wi ), []( window_view & window )
        {
            window.send_message( motor::application::show_message( { true } ) );
            window.send_message( motor::application::vsync_message_t( { true } ) );
        } );

        _camera.make_perspective_fov( float_t( wi.w ), float_t( wi.h ),
            motor::math::angle< float_t >::degree_to_radian( 30.0f ), 0.1f, 1000.0f );
        _camera.look_at( motor::math::vec3f_t( 0.0f, 0.0f, 200.0f ),
            motor::math::vec3f_t( 0.0f, 1.0f, 0.0f ), motor::math::vec3f_t( 0.0f ) );

        _cube = scene_geometry::make_cube();
        motor::scene::logic_leaf_t cube;
        add_animation( cube );
        add_shader( cube );

        motor::graphics::render_state_sets_t state;
        state.depth_s.do_change = true;
        state.depth_s.ss.do_activate = true;
        state.depth_s.ss.do_depth_write = true;
        state.polygon_s.do_change = true;
        state.polygon_s.ss.do_activate = true;
        state.polygon_s.ss.ff = motor::graphics::front_face::counter_clock_wise;
        state.polygon_s.ss.cm = motor::graphics::cull_mode::back;
        state.clear_s.do_change = true;
        state.clear_s.ss.do_activate = true;
        state.clear_s.ss.do_color_clear = true;
        state.clear_s.ss.do_depth_clear = true;
        state.clear_s.ss.clear_color = motor::math::vec4f_t( 0.5f, 0.9f, 0.5f, 1.0f );

        motor::graphics::state_object_t settings( "animation_states" );
        settings.add_render_state_set( state );

        motor::scene::logic_group_t root;
        root.add_component( motor::shared(
            motor::scene::render_settings_component_t( motor::shared( std::move( settings ) ) ) ) );
        root.add_child( motor::shared( std::move( cube ) ) );
        _root = motor::shared( std::move( root ) );
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t sv ) noexcept override
    {
        if( sv.close_changed ) close();

        if( sv.resize_changed && sv.resize_msg.w && sv.resize_msg.h )
        {
            _camera.set_sensor_dims( float_t( sv.resize_msg.w ), float_t( sv.resize_msg.h ) );
            _camera.perspective_fov();
        }
    }

    void_t on_update( update_data_in_t data ) noexcept override
    {
        _seconds = std::fmod( _seconds + data.sec_dt * 0.5f, 3.0f );
        _time->borrow_time_is()->set_value( _seconds );

        scene_animation::evaluate_pose( _time, _done, _pose_ready );

        motor::scene::variable_update_visitor_t variables;
        motor::scene::node_t::traverser( _root ).apply( &variables );

        motor::scene::trafo_visitor_t transforms;
        motor::scene::node_t::traverser( _root ).apply( &transforms );
    }

    void_t on_first_frame( window_id_t const, motor::graphics::gen4::frontend_ptr_t const fe,
        render_data_in_t ) noexcept override
    {
        fe->configure< motor::graphics::geometry_object_t >( &_cube );
    }

    void_t on_render( window_id_t const, motor::graphics::gen4::frontend_ptr_t const fe,
        render_data_in_t ) noexcept override
    {
        motor::scene::render_visitor_t render( fe, &_camera );
        motor::scene::node_t::traverser( _root ).apply( &render );
    }

    void_t on_shutdown( void_t ) noexcept override
    {
        motor::wire::release( motor::move( _time ) );
        motor::wire::release( motor::move( _done ) );
        motor::release( motor::move( _root ) );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< animation_app >();
}
