#include <motor/platform/global.h>

#include <motor/gfx/camera/generic_camera.h>
#include <motor/gfx/primitive/primitive_render_3d.h>
#include <motor/math/utility/angle.hpp>
#include <motor/math/animation/keyframe_sequence.hpp>

using namespace motor::core::types;

namespace
{
using vec3_t = motor::math::vec3f_t;
using color_t = motor::math::vec4f_t;
using vector_track_t = motor::math::keyframe_sequence< motor::math::cubic_hermit_spline< vec3_t > >;
using scalar_track_t =
    motor::math::keyframe_sequence< motor::math::linear_bezier_spline< float_t > >;

class keyframe_app : public motor::application::app
{
    motor::graphics::state_object_t _state{ "root_render_states" };
    motor::gfx::primitive_render_3d_t _renderer;
    motor::gfx::generic_camera_t _camera;

    vector_track_t _position{ motor::math::time_remap_funk_type::cycle };
    vector_track_t _color{ motor::math::time_remap_funk_type::cycle };
    scalar_track_t _radius{ motor::math::time_remap_funk_type::cycle };
    size_t _elapsed_us = 0;

    void_t set_keyframes( void_t )
    {
        _position.insert( { 0, vec3_t( -100.0f, -100.0f, 100.0f ) } );
        _position.insert( { 1000, vec3_t( -100.0f, 100.0f, -100.0f ) } );
        _position.insert( { 2000, vec3_t( 100.0f, 100.0f, 100.0f ) } );
        _position.insert( { 3000, vec3_t( 100.0f, -100.0f, -100.0f ) } );
        _position.insert( { 4000, vec3_t( -100.0f, -100.0f, 100.0f ) } );

        _color.insert( { 0, vec3_t( 0.95f, 0.3f, 0.2f ) } );
        _color.insert( { 1000, vec3_t( 0.95f, 0.75f, 0.2f ) } );
        _color.insert( { 2000, vec3_t( 0.25f, 0.85f, 0.55f ) } );
        _color.insert( { 3000, vec3_t( 0.2f, 0.45f, 0.95f ) } );
        _color.insert( { 4000, vec3_t( 0.95f, 0.3f, 0.2f ) } );

        // The radius has its own period and uses linear interpolation.
        _radius.insert( { 0, 30.0f } );
        _radius.insert( { 1000, 50.0f } );
        _radius.insert( { 2000, 20.0f } );
        _radius.insert( { 3000, 60.0f } );
        _radius.insert( { 10000, 10.0f } );
        _radius.insert( { 11000, 30.0f } );
    }

    void_t on_init( void_t ) noexcept override
    {
        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "Position, color and radius keyframes";
        create_window( window );

        _renderer.init( "keyframes" );
        _camera.make_perspective_fov( float_t( window.w ), float_t( window.h ),
            motor::math::angle< float_t >::degree_to_radian( 45.0f ), 1.0f, 1500.0f );
        _camera.look_at( vec3_t( 0.0f, 0.0f, -600.0f ), vec3_t::up, vec3_t( 0.0f ) );

        motor::graphics::render_state_sets_t state;
        state.depth_s.do_change = true;
        state.depth_s.ss.do_activate = true;
        state.depth_s.ss.do_depth_write = true;

        state.clear_s.do_change = true;
        state.clear_s.ss.do_activate = true;
        state.clear_s.ss.do_color_clear = true;
        state.clear_s.ss.do_depth_clear = true;
        state.clear_s.ss.clear_color = color_t( 0.035f, 0.04f, 0.055f, 1.0f );
        _state.add_render_state_set( state );

        set_keyframes();
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t events ) noexcept override
    {
        if( events.close_changed )
        {
            close();
        }

        auto const & size = events.resize_msg;

        if( events.resize_changed && size.resize && size.w && size.h )
        {
            _camera.set_sensor_dims( float_t( size.w ), float_t( size.h ) );
            _camera.perspective_fov();
        }
    }

    void_t on_graphics( graphics_data_in_t data ) noexcept override
    {
        _elapsed_us += data.micro_dt;
        motor::math::time_ms_t const time = _elapsed_us / 1000;

        auto const position = _position( time );
        color_t const color( _color( time ), 1.0f );
        float_t const radius = _radius( time );

        auto const rotation = _camera.get_transformation().get_rotation_matrix();
        _renderer.draw_circle( rotation, position, radius, color, color, 48 );

        _renderer.set_view_proj( _camera.mat_view(), _camera.mat_proj() );
        _renderer.prepare_for_rendering();
    }

    void_t on_first_frame( window_id_t const, motor::graphics::gen4::frontend_ptr_t const fe,
        render_data_in_t ) noexcept override
    {
        fe->configure< motor::graphics::state_object_t >( &_state );
        _renderer.configure( fe );
    }

    void_t on_render( window_id_t const, motor::graphics::gen4::frontend_ptr_t const fe,
        render_data_in_t ) noexcept override
    {
        _renderer.prepare_for_rendering( fe );

        fe->push( &_state );
        _renderer.render( fe );
        fe->pop( motor::graphics::gen4::backend::pop_type::render_state );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< keyframe_app >();
}
