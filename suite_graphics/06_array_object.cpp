#include <motor/platform/global.h>

#include <motor/graphics/object/msl_object.h>
#include "array_scene.hpp"

using namespace motor::core::types;

namespace
{
namespace gfx = motor::graphics;
using frontend_t = gfx::gen4::frontend_ptr_t;

class cube_app : public motor::application::app
{
    gfx::state_object_t _state;
    gfx::geometry_object_t _geometry;
    gfx::array_object_t _objects;
    gfx::msl_object_mtr_t _draw = nullptr;

    float_t _time = 0.0f;
    float_t _aspect = 1.5f;

    void_t on_init( void_t ) noexcept override
    {
        auto window = motor::application::window_info_t::create(
            100, 100, 960, 640, motor::application::graphics_generation::gen4_auto );
        window.window_name = "Array object - MSL";
        create_window( window );

        _state = array_scene::make_state();
        _geometry = array_scene::make_cubes();
        _objects = array_scene::make_array();

        _draw = motor::shared( gfx::msl_object_t( "array_cubes" ) );
        _draw->add( gfx::msl_api_type::msl_4_0, R"(
            config array_cubes
            {
                vertex_shader
                {
                    uint_t vid : vertex_id ;
                    data_buffer_t u_data ;

                    in vec4_t pos : position ;
                    out vec4_t pos : position ;
                    out vec4_t col : color ;

                    void main()
                    {
                        int_t base = ( vid / 36 ) * 2 ;
                        vec4_t placement = fetch_data( u_data, base ) ;
                        vec4_t color = fetch_data( u_data, base + 1 ) ;

                        vec3_t p = in.pos.xyz ' placement.zww + vec3_t( placement.xy, 0.5 ) ;
                        out.pos = vec4_t( p, 1.0 ) ;
                        out.col = vec4_t( color.xyz ' as_vec3( in.pos.w ), color.w ) ;
                    }
                }

                pixel_shader
                {
                    in vec4_t col : color ;
                    out vec4_t color : color0 ;

                    void main()
                    {
                        out.color = in.col ;
                    }
                }
            }
        )" );

        _draw->link_geometry( "cubes" );

        auto variables = motor::shared( gfx::variable_set_t() );
        variables->array_variable( "u_data" )->set( _objects.name() );
        _draw->add_variable_set( motor::move( variables ) );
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
            _aspect = float_t( size.w ) / float_t( size.h );
        }
    }

    void_t on_graphics( graphics_data_in_t data ) noexcept override
    {
        _time = std::fmod( _time + data.sec_dt * 2.0f, motor::math::constants< float_t >::pix2() );
        array_scene::update_array( _objects, _time, _aspect );
    }

    void_t on_first_frame(
        window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        fe->configure< gfx::state_object_t >( &_state );
        fe->configure< gfx::geometry_object_t >( &_geometry );
        fe->configure< gfx::array_object_t >( &_objects );
        fe->configure< gfx::msl_object_t >( _draw );
    }

    void_t on_render( window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        fe->update( &_objects );

        fe->push( &_state );
        fe->render( _draw, {} );
        fe->pop( gfx::gen4::backend_t::pop_type::render_state );
    }

    void_t on_shutdown( void_t ) noexcept override
    {
        motor::release( motor::move( _draw ) );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< cube_app >();
}
