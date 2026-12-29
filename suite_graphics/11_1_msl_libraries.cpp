#include <motor/platform/global.h>

#include <motor/graphics/object/msl_object.h>

#include "shader_quad.hpp"
#include "shader_source.hpp"

using namespace motor::core::types;

namespace
{
namespace gfx = motor::graphics;

class library_app : public motor::application::app
{
    gfx::geometry_object_t _quad;
    gfx::image_object_t _checker;
    gfx::msl_object_mtr_t _shader = nullptr;
    gfx::msl_object_mtr_t _library = nullptr;

    void_t on_init( void_t ) noexcept override
    {
        motor::io::database_t db( DATAPATH, "working", "data" );

        auto const math =
            shader_source::read( db, motor::io::location_t( "shaders.12_msl_libraries.math.msl" ) );
        auto const source = shader_source::read(
            db, motor::io::location_t( "shaders.12_msl_libraries.render.msl" ) );

        if( math.empty() || source.empty() )
        {
            close();
            return;
        }

        // Register the library before compiling the shader that calls msl.math.
        _library = motor::shared( gfx::msl_object_t( "" ) );
        _library->add( gfx::msl_api_type::msl_4_0, math );

        _quad = shader_quad::make_quad( 0.5f );
        _checker = shader_quad::make_checkerboard();

        _shader = motor::shared( gfx::msl_object_t( "render" ) );
        _shader->add( gfx::msl_api_type::msl_4_0, source );
        _shader->link_geometry( _quad.name() );

        auto vars = motor::shared( gfx::variable_set_t() );
        vars->texture_variable( "u_tex" )->set( _checker.name() );
        vars->data_variable< motor::math::vec4f_t >( "u_color" )
            ->set( motor::math::vec4f_t( 1.0f, 0.0f, 0.0f, 1.0f ) );
        _shader->add_variable_set( motor::move( vars ) );

        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "MSL - library dependency";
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

    void_t on_first_frame(
        window_id_t const, gfx::gen4::frontend_ptr_t const fe, render_data_in_t ) noexcept override
    {
        fe->configure< gfx::geometry_object_t >( &_quad );
        fe->configure< gfx::image_object_t >( &_checker );
        fe->configure< gfx::msl_object_t >( _library );
        fe->configure< gfx::msl_object_t >( _shader );
    }

    void_t on_render(
        window_id_t const, gfx::gen4::frontend_ptr_t const fe, render_data_in_t ) noexcept override
    {
        fe->render( _shader, gfx::gen4::backend_t::render_detail_t{} );
    }

    void_t on_shutdown( void_t ) noexcept override
    {
        motor::release( motor::move( _shader ) );
        motor::release( motor::move( _library ) );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< library_app >();
}
