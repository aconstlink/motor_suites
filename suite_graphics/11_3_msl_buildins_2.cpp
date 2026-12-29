#include <motor/platform/global.h>

#include <motor/graphics/object/msl_object.h>

#include "shader_quad.hpp"
#include "shader_source.hpp"

#include <cmath>

using namespace motor::core::types;

namespace
{
namespace gfx = motor::graphics;

class fbm_app : public motor::application::app
{
    gfx::geometry_object_t _quad;
    gfx::msl_object_mtr_t _shader = nullptr;

    float_t _scale = 10.0f;
    float_t _layer = 1.0f;
    bool_t _animate = false;

    void_t on_init( void_t ) noexcept override
    {
        motor::io::database_t db( DATAPATH, "working", "data" );
        auto const source = shader_source::read(
            db, motor::io::location_t( "shaders.13_msl_buildins_2.render.msl" ) );

        if( source.empty() )
        {
            close();
            return;
        }

        _quad = shader_quad::make_quad( 1.0f );

        _shader = motor::shared( gfx::msl_object_t( "render" ) );
        _shader->add( gfx::msl_api_type::msl_4_0, source );
        _shader->link_geometry( _quad.name() );
        _shader->add_variable_set( motor::shared( gfx::variable_set_t() ) );

        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "MSL - fractal Brownian motion";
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

    void_t on_graphics( graphics_data_in_t data ) noexcept override
    {
        if( !_shader )
        {
            return;
        }

        if( _animate )
        {
            _layer = std::fmod( _layer + data.sec_dt, 20.0f );
        }

        auto * const vars = _shader->borrow_variable_set( 0 ).vs;
        vars->data_variable< float_t >( "u_scale" )->set( _scale );
        vars->data_variable< float_t >( "u_layer" )->set( _layer );
    }

    void_t on_first_frame(
        window_id_t const, gfx::gen4::frontend_ptr_t const fe, render_data_in_t ) noexcept override
    {
        fe->configure< gfx::geometry_object_t >( &_quad );
        fe->configure< gfx::msl_object_t >( _shader );
    }

    void_t on_render(
        window_id_t const, gfx::gen4::frontend_ptr_t const fe, render_data_in_t ) noexcept override
    {
        fe->render( _shader, gfx::gen4::backend_t::render_detail_t{} );
    }

    bool_t on_tool( window_id_t const, tool_data_ref_t ) noexcept override
    {
        if( ImGui::Begin( "Fractal Brownian motion" ) )
        {
            ImGui::SliderFloat( "Scale", &_scale, 1.0f, 20.0f );
            ImGui::SliderFloat( "Slice", &_layer, 0.0f, 20.0f );
            ImGui::Checkbox( "Animate slice", &_animate );
        }
        ImGui::End();

        return true;
    }

    void_t on_shutdown( void_t ) noexcept override
    {
        motor::release( motor::move( _shader ) );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< fbm_app >();
}
