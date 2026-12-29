#include <motor/platform/global.h>

#include <motor/graphics/object/msl_object.h>
#include <motor/math/utility/fn.hpp>

#include <cmath>

using namespace motor::core::types;

namespace
{
namespace gfx = motor::graphics;

class ghosting_app : public motor::application::app
{
    gfx::state_object_t _state{ "clear_to_black" };
    gfx::geometry_object_t _square;
    gfx::msl_object_mtr_t _shader = nullptr;
    float_t _phase = 0.0f;
    float_t _aspect = 1.0f;

    void_t make_square( void_t )
    {
        using point_t = motor::math::vec2f_t;

        gfx::vertex_buffer_t vertices;
        vertices.add_layout_element(
            gfx::vertex_attribute::position, gfx::type::tfloat, gfx::type_struct::vec2 );
        vertices.resize( 6 ).update< point_t >( []( point_t * const data, size_t const )
        {
            data[ 0 ] = point_t( -1.0f, -1.0f );
            data[ 1 ] = point_t( -1.0f, 1.0f );
            data[ 2 ] = point_t( 1.0f, 1.0f );

            data[ 3 ] = data[ 0 ];
            data[ 4 ] = data[ 2 ];
            data[ 5 ] = point_t( 1.0f, -1.0f );
        } );

        _square = gfx::geometry_object_t(
            "square", gfx::primitive_type::triangles, std::move( vertices ) );
    }

    void_t on_init( void_t ) noexcept override
    {
        gfx::render_state_sets_t state;
        state.clear_s.do_change = true;
        state.clear_s.ss.do_activate = true;
        state.clear_s.ss.do_color_clear = true;
        state.clear_s.ss.clear_color = motor::math::vec4f_t( 0.0f, 0.0f, 0.0f, 1.0f );
        _state.add_render_state_set( state );

        make_square();

        _shader = motor::shared( gfx::msl_object_t( "moving_square" ) );
        _shader->add( gfx::msl_api_type::msl_4_0, R"(
            config moving_square
            {
                vertex_shader
                {
                    in vec2_t pos : position ;
                    out vec4_t pos : position ;

                    float_t u_x ;
                    vec2_t u_half_size ;

                    void main()
                    {
                        vec2_t p = in.pos ' u_half_size + vec2_t( u_x, 0.0 ) ;
                        out.pos = vec4_t( p, 0.0, 1.0 ) ;
                    }
                }

                pixel_shader
                {
                    out vec4_t color : color ;

                    void main()
                    {
                        out.color = vec4_t( 1.0, 1.0, 1.0, 1.0 ) ;
                    }
                }
            }
        )" );

        _shader->link_geometry( _square.name() );
        _shader->add_variable_set( motor::shared( gfx::variable_set_t() ) );

        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "Ghosting - moving white square";
        _aspect = float_t( window.w ) / float_t( window.h );
        create_window( window );
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t events ) noexcept override
    {
        auto const & size = events.resize_msg;

        if( events.resize_changed && size.resize && size.w && size.h )
        {
            _aspect = float_t( size.w ) / float_t( size.h );
        }

        if( events.close_changed )
        {
            close();
        }
    }

    void_t on_graphics( graphics_data_in_t data ) noexcept override
    {
        // Two full swings per second, independent of the frame rate.
        _phase = std::fmod( _phase + data.sec_dt * 2.0f, 1.0f );
        float_t const x = 0.7f * std::sin( _phase * motor::math::constants< float_t >::pix2() );

        motor::math::vec2f_t const half_size = _aspect >= 1.0f
                                                   ? motor::math::vec2f_t( 0.06f / _aspect, 0.06f )
                                                   : motor::math::vec2f_t( 0.06f, 0.06f * _aspect );

        auto * const vars = _shader->borrow_variable_set( 0 ).vs;
        vars->data_variable< float_t >( "u_x" )->set( x );
        vars->data_variable< motor::math::vec2f_t >( "u_half_size" )->set( half_size );
    }

    void_t on_first_frame(
        window_id_t const, gfx::gen4::frontend_ptr_t const fe, render_data_in_t ) noexcept override
    {
        fe->configure< gfx::state_object_t >( &_state );
        fe->configure< gfx::geometry_object_t >( &_square );
        fe->configure< gfx::msl_object_t >( _shader );
    }

    void_t on_render(
        window_id_t const, gfx::gen4::frontend_ptr_t const fe, render_data_in_t ) noexcept override
    {
        fe->push( &_state );
        fe->render( _shader, gfx::gen4::backend_t::render_detail_t{} );
        fe->pop( gfx::gen4::backend_t::pop_type::render_state );
    }

    void_t on_shutdown( void_t ) noexcept override
    {
        motor::release( motor::move( _shader ) );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< ghosting_app >();
}
