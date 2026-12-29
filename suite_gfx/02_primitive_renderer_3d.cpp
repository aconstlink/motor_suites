#include <motor/platform/global.h>

#include <motor/gfx/camera/generic_camera.h>
#include <motor/gfx/primitive/primitive_render_3d.h>
#include <motor/math/interpolation/interpolate.hpp>
#include <motor/math/utility/angle.hpp>
#include <motor/math/utility/constants.hpp>
#include <motor/math/utility/fn.hpp>

#include <cmath>

using namespace motor::core::types;

namespace
{
using point_t = motor::math::vec3f_t;
using color_t = motor::math::vec4f_t;

class primitives_3d : public motor::application::app
{
    motor::gfx::primitive_render_3d_t _renderer;
    motor::gfx::generic_camera_t _camera;
    motor::graphics::state_object_t _state;
    float_t _phase = 0.0f;

    void_t on_init( void_t ) noexcept override
    {
        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "3D primitives";
        create_window( window );

        _renderer.init( "primitives_3d" );
        float_t const fov = motor::math::angle< float_t >::degree_to_radian( 45.0f );
        _camera.make_perspective_fov(
            float_t( window.w ), float_t( window.h ), fov, 1.0f, 1000.0f );

        motor::graphics::render_state_sets_t states;
        states.depth_s.do_change = true;
        states.depth_s.ss.do_activate = true;
        states.depth_s.ss.do_depth_write = true;

        states.polygon_s.do_change = true;
        states.polygon_s.ss.do_activate = true;
        states.polygon_s.ss.ff = motor::graphics::front_face::clock_wise;
        states.polygon_s.ss.cm = motor::graphics::cull_mode::back;

        states.clear_s.do_change = true;
        states.clear_s.ss.do_activate = true;
        states.clear_s.ss.do_color_clear = true;
        states.clear_s.ss.do_depth_clear = true;
        states.clear_s.ss.clear_color = color_t( 0.5f, 0.9f, 0.5f, 1.0f );

        _state = motor::graphics::state_object_t( "primitive_states" );
        _state.add_render_state_set( states );
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t events ) noexcept override
    {
        if( events.close_changed )
        {
            close();
        }

        auto const & resize = events.resize_msg;

        if( events.resize_changed && resize.resize && resize.w && resize.h )
        {
            _camera.set_sensor_dims( float_t( resize.w ), float_t( resize.h ) );
            _camera.perspective_fov();
        }
    }

    void_t on_graphics( graphics_data_in_t data ) noexcept override
    {
        _phase = motor::math::fn< float_t >::mod( _phase + data.sec_dt * 0.25f, 1.0f );
        float_t const t = std::abs( 2.0f * _phase - 1.0f );

        auto const eye = motor::math::interpolation< point_t >::linear(
            point_t( -500.0f, 0.0f, -100.0f ), point_t( 500.0f, 0.0f, -200.0f ), t );
        _camera.look_at( eye, point_t( 0.0f, 1.0f, 0.0f ), point_t( 0.0f ) );

        size_t const spokes = 10;
        float_t const step = 2.0f * motor::math::constants< float_t >::pi() / float_t( spokes );

        for( size_t i = 0; i < spokes; ++i )
        {
            float_t const angle = float_t( i ) * step;
            point_t const end( 100.0f * std::cos( angle ), 100.0f * std::sin( angle ), 10.0f );
            _renderer.draw_line( point_t( 0.0f ), end, color_t( 1.0f ) );
        }

        _renderer.draw_tri( point_t( -10.0f, -10.0f, 0.0f ), point_t( 0.0f, 10.0f, 0.0f ),
            point_t( 10.0f, -10.0f, 0.0f ), color_t( 1.0f ) );

        size_t const count = 10;
        float_t const radius = motor::math::interpolation< float_t >::linear( 5.0f, 15.0f, t );

        for( size_t i = 0; i < count; ++i )
        {
            point_t const center( -180.0f + 40.0f * float_t( i ), -50.0f, 100.0f );
            float_t const shade = float_t( i ) / float_t( count - 1 );

            _renderer.draw_tri( center + point_t( -radius, -radius, 0.0f ),
                center + point_t( 0.0f, radius, 0.0f ), center + point_t( radius, -radius, 0.0f ),
                color_t( shade, 1.0f, shade, 1.0f ) );
        }

        _renderer.draw_circle( motor::math::mat3f_t::make_identity(), point_t( 0.0f, 0.0f, 50.0f ),
            30.0f, color_t( 0.5f, 0.5f, 0.5f, 1.0f ), color_t( 1.0f ), 20 );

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
    return motor::platform::global_t::create_and_exec< primitives_3d >();
}
