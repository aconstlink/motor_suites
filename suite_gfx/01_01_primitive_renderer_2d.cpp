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

class batched_primitives : public motor::application::app
{
    motor::gfx::primitive_render_2d_t _renderer;
    float_t _phase = 0.0f;

    void_t on_init( void_t ) noexcept override
    {
        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "2D primitives - batched draws";
        create_window( window );

        _renderer.init( "batched_primitives" );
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

        // Each callback computes its own geometry from the index, independent of call order.
        _renderer.draw_lines( 0, lines, [ & ]( size_t const i )
        {
            float_t const x = column( i, lines );
            float_t const t = float_t( i ) / float_t( lines );
            color_t const color( t, _phase, 1.0f - t, 1.0f );

            return motor::gfx::line_render_2d_t::line_t{
                { point_t( x, 0.35f ), point_t( x, 0.9f ) }, color };
        } );

        _renderer.draw_lines( 0, lines, [ & ]( size_t const i )
        {
            float_t const x = column( i, lines );
            float_t const t = float_t( i ) / float_t( lines );
            color_t const color( 1.0f - t, t, _phase, 1.0f );

            return motor::gfx::line_render_2d_t::line_t{
                { point_t( x, -0.25f ), point_t( x, -0.9f ) }, color };
        } );

        auto const fill = [ & ]( size_t const i )
        {
            float_t const alpha = 0.5f + 0.5f * float_t( i ) / float_t( shapes );

            return i == active ? color_t( 1.0f, 0.3f, 0.2f, 1.0f )
                               : color_t( 0.65f, 0.65f, 0.65f, alpha );
        };

        _renderer.draw_tris( 1, shapes, [ & ]( size_t const i )
        {
            float_t const x = column( i, shapes );

            return motor::gfx::tri_render_2d_t::tri_md_t{
                { point_t( x - 0.02f, -0.04f ), point_t( x + 0.02f, -0.04f ), point_t( x, 0.04f ) },
                fill( i ) };
        } );

        _renderer.draw_rects_border( 0, shapes, [ & ]( size_t const i )
        {
            float_t const x = column( i, shapes );
            color_t const border( 0.5f, 1.0f, 0.5f, 1.0f );

            return motor::gfx::primitive_render_2d_t::rect_t{
                { point_t( x - 0.02f, 0.10f ), point_t( x - 0.02f, 0.18f ),
                    point_t( x + 0.02f, 0.18f ), point_t( x + 0.02f, 0.10f ) },
                fill( i ), border };
        } );

        _renderer.draw_circles_border( 1, 20, shapes, [ & ]( size_t const i )
        {
            point_t const center( column( i, shapes ), -0.14f );
            color_t const border( 0.5f, 0.5f, 1.0f, 1.0f );

            return motor::gfx::primitive_render_2d_t::circle_t{ center, 0.022f, fill( i ), border };
        } );

        _renderer.draw_circles( 1, 20, shapes, [ & ]( size_t const i )
        {
            point_t const center( column( i, shapes ), 0.26f );
            return motor::gfx::primitive_render_2d_t::circle_t{ center, 0.022f, fill( i ), {} };
        } );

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
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< batched_primitives >();
}
