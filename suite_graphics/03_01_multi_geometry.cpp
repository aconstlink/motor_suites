#include <motor/platform/global.h>

#include <motor/graphics/object/geometry_object.h>
#include <motor/graphics/object/msl_object.h>
#include <motor/graphics/object/state_object.h>

#include <motor/math/utility/constants.hpp>

#include <cmath>

using namespace motor::core::types;

namespace
{
namespace gfx = motor::graphics;
using backend_t = gfx::gen4::backend_t;
using frontend_t = gfx::gen4::frontend_ptr_t;
using point_t = motor::math::vec2f_t;
using color_t = motor::math::vec4f_t;

struct vertex
{
    point_t position;
    color_t color;
};

gfx::geometry_object_t make_polygon(
    motor::string_in_t name, size_t const sides, color_t const & color )
{
    gfx::vertex_buffer_t vertices;
    vertices.add_layout_element(
        gfx::vertex_attribute::position, gfx::type::tfloat, gfx::type_struct::vec2 );
    vertices.add_layout_element(
        gfx::vertex_attribute::color0, gfx::type::tfloat, gfx::type_struct::vec4 );

    vertices.resize( sides + 1 )
        .update< vertex >( [ & ]( vertex * const data, size_t const )
    {
        data[ 0 ] = { point_t( 0.0f ), color_t( 1.0f ) };

        float_t const step = motor::math::constants< float_t >::pix2() / float_t( sides );

        for( size_t i = 0; i < sides; ++i )
        {
            float_t const angle = ( float_t( i ) + 0.5f ) * step;
            data[ i + 1 ] = { point_t( std::sin( angle ), std::cos( angle ) ), color };
        }
    } );

    gfx::index_buffer_t indices;
    indices.set_layout_element( gfx::type::tuint );
    indices.resize( sides * 3 )
        .update< uint_t >( [ sides ]( uint_t * const data, size_t const )
    {
        for( size_t i = 0; i < sides; ++i )
        {
            data[ 3 * i ] = 0;
            data[ 3 * i + 1 ] = uint_t( i + 1 );
            data[ 3 * i + 2 ] = uint_t( ( i + 1 ) % sides + 1 );
        }
    } );

    return gfx::geometry_object_t(
        name, gfx::primitive_type::triangles, std::move( vertices ), std::move( indices ) );
}

class multi_geometry_app : public motor::application::app
{
    gfx::state_object_t _state{ "screen" };
    gfx::geometry_object_t _square;
    gfx::geometry_object_t _octagon;
    gfx::msl_object_mtr_t _shader = nullptr;

    void_t on_init( void_t ) noexcept override
    {
        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "Multiple geometries - static links";
        create_window( window );

        _square = make_polygon( "square", 4, color_t( 1.0f, 0.15f, 0.12f, 1.0f ) );
        _octagon = make_polygon( "octagon", 8, color_t( 1.0f, 0.8f, 0.05f, 1.0f ) );

        _shader = motor::shared( gfx::msl_object_t( "colored_shapes" ) );
        _shader->add( gfx::msl_api_type::msl_4_0, R"(
            config colored_shapes
            {
                vertex_shader
                {
                    in vec2_t pos : position ;
                    in vec4_t color : color0 ;
                    out vec4_t pos : position ;
                    out vec4_t color : color0 ;

                    float_t offset_x ;

                    void main()
                    {
                        vec2_t pos = in.pos ' vec2_t( 0.375, 0.5 ) ;
                        out.pos = vec4_t( pos.x + offset_x, pos.y, 0.0, 1.0 ) ;
                        out.color = in.color ;
                    }
                }

                pixel_shader
                {
                    in vec4_t color : color0 ;
                    out vec4_t color : color0 ;

                    void main()
                    {
                        out.color = in.color ;
                    }
                }
            }
        )" );

        // Both shapes use the same vertex layout and shader.
        _shader->link_geometry( { _square.name(), _octagon.name() } );

        for( float_t const x : { -0.5f, 0.5f } )
        {
            auto variables = motor::shared( gfx::variable_set_t() );
            variables->data_variable< float_t >( "offset_x" )->set( x );
            _shader->add_variable_set( motor::move( variables ) );
        }

        gfx::render_state_sets_t state;
        state.depth_s.do_change = true;
        state.depth_s.ss.do_activate = false;
        state.clear_s.do_change = true;
        state.clear_s.ss.do_activate = true;
        state.clear_s.ss.do_color_clear = true;
        state.clear_s.ss.clear_color = color_t( 0.06f, 0.08f, 0.12f, 1.0f );

        _state.add_render_state_set( state );
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t events ) noexcept override
    {
        if( events.close_changed )
        {
            close();
        }
    }

    void_t on_first_frame(
        window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        fe->configure< gfx::state_object_t >( &_state );
        fe->configure< gfx::geometry_object_t >( &_square );
        fe->configure< gfx::geometry_object_t >( &_octagon );
        fe->configure< gfx::msl_object_t >( _shader );
    }

    void_t on_render( window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        fe->push( &_state );

        for( size_t i = 0; i < 2; ++i )
        {
            backend_t::render_detail_t detail;
            detail.geo = i;
            detail.varset = i;

            fe->render( _shader, detail );
        }

        fe->pop( backend_t::pop_type::render_state );
    }

    void_t on_shutdown( void_t ) noexcept override
    {
        motor::release( motor::move( _shader ) );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< multi_geometry_app >();
}
