#include <motor/platform/global.h>

#include <motor/graphics/object/msl_object.h>

#include "shader_quad.hpp"
#include "shader_source.hpp"

using namespace motor::core::types;

namespace
{
namespace gfx = motor::graphics;

class reload_app : public motor::application::app
{
    gfx::geometry_object_t _quad;
    gfx::image_object_t _checker;
    gfx::msl_object_mtr_t _shader = nullptr;

    motor::io::database_t _db{ DATAPATH, "working", "data" };
    motor::io::location_t _location{ "shaders.11_msl_auto.msl" };
    motor::io::monitor_mtr_t _monitor = nullptr;
    bool_t _reload = false;

    void_t on_init( void_t ) noexcept override
    {
        auto const source = shader_source::read( _db, _location );

        if( source.empty() )
        {
            close();
            return;
        }

        _quad = shader_quad::make_quad( 0.5f );
        _checker = shader_quad::make_checkerboard();

        _shader = motor::shared( gfx::msl_object_t( "msl_quad" ) );
        _shader->add( gfx::msl_api_type::msl_4_0, source );
        _shader->link_geometry( _quad.name() );

        auto vars = motor::shared( gfx::variable_set_t() );
        vars->texture_variable( "u_tex" )->set( _checker.name() );
        vars->data_variable< motor::math::vec4f_t >( "u_color" )
            ->set( motor::math::vec4f_t( 1.0f, 0.0f, 0.0f, 1.0f ) );
        _shader->add_variable_set( motor::move( vars ) );

        _monitor = motor::shared( motor::io::monitor_t() );
        _db.attach( motor::share( _monitor ) );

        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "MSL - live shader reload";
        create_window( window );
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t events ) noexcept override
    {
        if( events.close_changed )
        {
            close();
        }
    }

    void_t on_update( update_data_in_t ) noexcept override
    {
        if( !_monitor )
        {
            return;
        }

        _monitor->for_each_and_swap( [ this ]( motor::io::location_cref_t location,
                                         motor::io::monitor_t::notify const event )
        {
            if( location == _location && event == motor::io::monitor_t::notify::change )
            {
                _reload = true;
            }
        } );
    }

    void_t on_first_frame(
        window_id_t const, gfx::gen4::frontend_ptr_t const fe, render_data_in_t ) noexcept override
    {
        fe->configure< gfx::geometry_object_t >( &_quad );
        fe->configure< gfx::image_object_t >( &_checker );
        fe->configure< gfx::msl_object_t >( _shader );
    }

    void_t on_render(
        window_id_t const, gfx::gen4::frontend_ptr_t const fe, render_data_in_t ) noexcept override
    {
        // The backend may still be compiling the previous version.
        if( _reload && !_shader->is_any_in_transit() )
        {
            auto const source = shader_source::read( _db, _location, true );

            if( !source.empty() )
            {
                _shader->clear_shaders().add( gfx::msl_api_type::msl_4_0, source );
                fe->configure< gfx::msl_object_t >( _shader );
            }

            _reload = false;
        }

        fe->render( _shader, gfx::gen4::backend_t::render_detail_t{} );
    }

    void_t on_shutdown( void_t ) noexcept override
    {
        if( _monitor )
        {
            _db.detach( _monitor );
            motor::release( motor::move( _monitor ) );
        }

        motor::release( motor::move( _shader ) );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< reload_app >();
}
