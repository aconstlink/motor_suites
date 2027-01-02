// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include "scene_geometry.hpp"
#include "scene_objects.hpp"

#include <motor/platform/global.h>
#include <motor/gfx/camera/generic_camera.h>
#include <motor/gfx/manager/msl_manager.h>
#include <motor/math/utility/angle.hpp>
#include <imgui.h>

#include <motor/scene/visitor/graphics/add_msl_to_set_visitor.hpp>
#include <motor/scene/visitor/graphics/render_visitor.h>
#include <motor/scene/visitor/trafo_visitor.h>
#include <motor/scene/visitor/variable_update_visitor.hpp>

using namespace motor::core::types;

namespace
{

class test_app : public motor::application::app
{
    static constexpr size_t shader_set = 0;
    motor::graphics::geometry_object_t _cube;
    motor::graphics::geometry_object_t _tetra;

    motor::scene::node_mtr_t _root = nullptr;
    motor::gfx::msl_manager_mtr_t _shaders = nullptr;

    motor::graphics::state_object_t _base{ "Scene state" };
    motor::gfx::generic_camera_t _camera{ 800.0f, 600.0f, 1.0f, 1000.0f };
    size_t _registration = size_t( -1 );
    bool_t _reload = false;
    bool_t _released = false;

    void_t init_shader( void_t )
    {
        _shaders =
            motor::shared( motor::gfx::msl_manager_t( motor::shared( motor::io::database_t() ) ) );
        _registration = _shaders->register_funk(
            [ this ]( motor::string_in_t, motor::graphics::msl_object_mtr_t const msl )
        {
            motor::scene::add_msl_to_set_visitor_t add_shader( shader_set, motor::share( msl ),
                []( motor::string_in_t name, motor::graphics::variable_set_mtr_t const variables )
            {
                auto * const value = variables->data_variable< motor::math::vec4f_t >( "color" );
                value->set( scene_objects::color( name, 1.0f ) );
            } );

            motor::scene::node_t::traverser( _root ).apply( &add_shader );
        } );
        _shaders->add( "scene_color", scene_objects::color_shader() );
    }

    void_t on_init( void_t ) noexcept override
    {
        motor::application::window_info_t wi;
        wi.window_name = "MSL manager and per-object colors";
        wi.w = 800;
        wi.h = 600;
        wi.gen = motor::application::graphics_generation::gen4_gl4;

        send_window_message( create_window( wi ), []( window_view & window )
        {
            window.send_message( motor::application::show_message( { true } ) );
            window.send_message( motor::application::vsync_message_t( { true } ) );
        } );

        auto const fov = motor::math::angle< float_t >::degree_to_radian( 45.0f );
        motor::math::vec3f_t const up( 0.0f, 1.0f, 0.0f );

        _camera.perspective_fov( fov );
        _camera.look_at(
            motor::math::vec3f_t( 0.0f, 0.0f, 100.0f ), up, motor::math::vec3f_t( 0.0f ) );

        motor::graphics::render_state_sets_t state;
        state.depth_s.do_change = true;
        state.depth_s.ss.do_activate = true;
        state.depth_s.ss.do_depth_write = true;
        state.clear_s.do_change = true;
        state.clear_s.ss.do_activate = true;
        state.clear_s.ss.do_color_clear = true;
        state.clear_s.ss.do_depth_clear = true;
        state.clear_s.ss.clear_color = motor::math::vec4f_t( 0.5f, 0.9f, 0.5f, 1.0f );
        state.polygon_s.do_change = true;
        state.polygon_s.ss.do_activate = true;
        state.polygon_s.ss.ff = motor::graphics::front_face::clock_wise;
        state.polygon_s.ss.cm = motor::graphics::cull_mode::back;
        _base.add_render_state_set( state );

        _cube = scene_geometry::make_cube();
        _tetra = scene_geometry::make_tetra();

        motor::scene::logic_group_t root;
        scene_objects::add_object(
            root, "Blue cube", "cube", motor::math::vec3f_t( -10.0f, 0.0f, 0.0f ) );
        scene_objects::add_object(
            root, "Red tetrahedron", "tetra", motor::math::vec3f_t( 10.0f, 0.0f, 10.0f ) );
        scene_objects::add_object(
            root, "Green tetrahedron", "tetra", motor::math::vec3f_t( 0.0f, 20.0f, 10.0f ) );
        _root = motor::shared( std::move( root ) );

        init_shader();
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
        fe->configure< motor::graphics::geometry_object_t >( &_cube );
        fe->configure< motor::graphics::geometry_object_t >( &_tetra );

        _shaders->on_render_init( fe );
    }

    void_t on_render( window_id_t const, motor::graphics::gen4::frontend_ptr_t const fe,
        render_data_in_t ) noexcept override
    {
        // Release and configure on separate frames. The manager keeps its one callback.
        if( _reload )
        {
            _shaders->on_render_release( fe );
            _reload = false;
            _released = true;
            return;
        }
        if( _released )
        {
            _shaders->on_render_init( fe );
            _released = false;
        }

        _shaders->on_render( fe );

        fe->push( &_base );
        motor::scene::render_visitor_t render( shader_set, fe, &_camera );
        motor::scene::node_t::traverser( _root ).apply( &render );
        fe->pop( motor::graphics::gen4::backend::pop_type::render_state );
    }

    bool_t on_tool( window_id_t const, tool_data_ref_t ) noexcept override
    {
        if( ImGui::Begin( "MSL manager" ) )
        {
            if( ImGui::Button( "Release and reinitialize shader" ) )
            {
                _reload = true;
            }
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
        fe->release< motor::graphics::state_object_t >( &_base );
    }

    void_t on_shutdown( void_t ) noexcept override
    {
        _shaders->unregister_funk( _registration );
        motor::release( motor::move( _shaders ) );
        motor::release( motor::move( _root ) );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< test_app >();
}
