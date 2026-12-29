#include <motor/platform/global.h>

#include <motor/gfx/camera/generic_camera.h>
#include <motor/gfx/primitive/primitive_render_3d.h>
#include <motor/math/utility/angle.hpp>
#include <motor/math/spline/quadratic_bezier_spline.hpp>

#include <cmath>

using namespace motor::core::types;

namespace
{
using point_t = motor::math::vec3f_t;
using color_t = motor::math::vec4f_t;
using spline_t = motor::math::quadratic_bezier_spline< point_t >;

class spline_app : public motor::application::app
{
    motor::graphics::state_object_t _state{ "root_render_states" };
    motor::gfx::primitive_render_3d_t _renderer;
    motor::gfx::generic_camera_t _camera;

    spline_t _rest{ { point_t( -50.0f, 0.0f, 0.0f ), point_t( -25.0f, 50.0f, 0.0f ),
                        point_t( 0.0f, 50.0f, 0.0f ), point_t( 50.0f, 0.0f, 0.0f ),
                        point_t( 100.0f, -50.0f, 0.0f ), point_t( 150.0f, 0.0f, 0.0f ),
                        point_t( 200.0f, -100.0f, 0.0f ), point_t( 250.0f, 0.0f, 0.0f ) },
        spline_t::init_type::construct };

    spline_t _curve;
    size_t _active = 1;
    float_t _phase = 0.0f;

    void_t on_init( void_t ) noexcept override
    {
        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "Quadratic Bezier spline";
        create_window( window );

        _renderer.init( "spline" );
        _camera.make_perspective_fov( float_t( window.w ), float_t( window.h ),
            motor::math::angle< float_t >::degree_to_radian( 45.0f ), 1.0f, 1500.0f );
        _camera.look_at(
            point_t( -80.0f, 90.0f, -520.0f ), point_t::up, point_t( 100.0f, -25.0f, 0.0f ) );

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

    void_t animate_point( float_t const seconds )
    {
        _phase += 0.5f * seconds;

        while( _phase >= 1.0f )
        {
            _phase -= 1.0f;
            _active = ( _active + 1 ) % _rest.ncp();
        }

        // Return to the rest position before moving the next control point.
        float_t const angle = _phase * motor::math::constants< float_t >::pix2();
        point_t const offset(
            std::sin( angle ), std::sin( 2.0f * angle ), 1.0f - std::cos( angle ) );

        _curve = _rest;
        _curve.change_point( _active, _rest.get_control_point( _active ) + offset * 16.0f );
    }

    void_t on_graphics( graphics_data_in_t data ) noexcept override
    {
        animate_point( data.sec_dt );

        size_t const steps = 20 * _curve.num_segments();
        auto previous = _curve( 0.0f );

        for( size_t i = 1; i <= steps; ++i )
        {
            auto const point = _curve( float_t( i ) / float_t( steps ) );
            _renderer.draw_line( previous, point, color_t( 1.0f, 0.9f, 0.3f, 1.0f ) );
            previous = point;
        }

        // Draw the control polygon and face the point markers towards the camera.
        auto const & points = _curve.control_points();
        auto const rotation = _camera.get_transformation().get_rotation_matrix();

        for( size_t i = 0; i < points.size(); ++i )
        {
            if( i > 0 )
            {
                _renderer.draw_line(
                    points[ i - 1 ], points[ i ], color_t( 0.4f, 0.65f, 0.9f, 1.0f ) );
            }

            auto const color = i == _active ? color_t( 1.0f, 0.25f, 0.2f, 1.0f ) : color_t( 1.0f );
            _renderer.draw_circle( rotation, points[ i ], 3.0f, color, color, 20 );
        }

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
    return motor::platform::global_t::create_and_exec< spline_app >();
}
