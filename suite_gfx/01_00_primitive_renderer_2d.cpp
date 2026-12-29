#include <motor/platform/global.h>

#include <motor/gfx/primitive/primitive_render_2d.h>
#include <motor/math/utility/fn.hpp>

using namespace motor::core::types;

namespace
{
using point_t = motor::math::vec2f_t;
using color_t = motor::math::vec4f_t;

float_t column( size_t const i, size_t const count )
{
    return -1.0f + 2.0f * ( float_t( i ) + 0.5f ) / float_t( count );
}

class single_primitives : public motor::application::app
{
    motor::gfx::primitive_render_2d_t _renderer;
    float_t _phase = 0.0f;

    void_t on_init( void_t ) noexcept override
    {
        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "2D primitives - single draws";
        create_window( window );

        _renderer.init( "single_primitives" );
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t events ) noexcept override
    {
        if( events.close_changed )
        {
            close();
        }
    }

    void_t on_graphics( graphics_data_in_t data ) noexcept override
    {
        _phase = motor::math::fn< float_t >::mod( _phase + data.sec_dt * 0.5f, 1.0f );

        size_t const lines = 1000;
        size_t const shapes = 40;
        size_t const active = size_t( _phase * float_t( shapes ) );

        for( size_t i = 0; i < lines; ++i )
        {
            float_t const x = column( i, lines );
            float_t const t = float_t( i ) / float_t( lines );

            _renderer.draw_line(
                0, point_t( x, 0.25f ), point_t( x, 0.9f ), color_t( t, _phase, 1.0f - t, 1.0f ) );
            _renderer.draw_line( 0, point_t( x, -0.25f ), point_t( x, -0.9f ),
                color_t( 1.0f - t, t, _phase, 1.0f ) );
        }

        // A single rectangle or circle uses two layers for its fill and outline.
        for( size_t i = 0; i < shapes; ++i )
        {
            float_t const x = column( i, shapes );
            float_t const alpha = 0.5f + 0.5f * float_t( i ) / float_t( shapes );
            color_t const fill = i == active ? color_t( 1.0f, 0.3f, 0.2f, 1.0f )
                                             : color_t( 0.65f, 0.65f, 0.65f, alpha );

            _renderer.draw_tri( 0, point_t( x - 0.02f, -0.04f ), point_t( x + 0.02f, -0.04f ),
                point_t( x, 0.04f ), fill );

            _renderer.draw_rect( 0, point_t( x - 0.02f, 0.10f ), point_t( x - 0.02f, 0.18f ),
                point_t( x + 0.02f, 0.18f ), point_t( x + 0.02f, 0.10f ), fill,
                color_t( 0.5f, 1.0f, 0.5f, 1.0f ) );

            _renderer.draw_circle(
                1, 20, point_t( x, -0.14f ), 0.022f, fill, color_t( 0.5f, 0.5f, 1.0f, 1.0f ) );
        }

        _renderer.prepare_for_rendering();
    }

    void_t on_first_frame( window_id_t const, motor::graphics::gen4::frontend_ptr_t const fe,
        render_data_in_t ) noexcept override
    {
        _renderer.configure( fe );
    }

    void_t on_render( window_id_t const, motor::graphics::gen4::frontend_ptr_t const fe,
        render_data_in_t ) noexcept override
    {
        _renderer.prepare_for_rendering( fe );
        _renderer.render( fe, 0 );
        _renderer.render( fe, 1 );
        _renderer.render( fe, 2 );
        _renderer.render( fe, 3 );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< single_primitives >();
}
