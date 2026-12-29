#include "shader_quad.hpp"

#include <motor/platform/global.h>

#include <motor/graphics/object/msl_object.h>
#include <motor/graphics/object/state_object.h>

using namespace motor::core::types;

namespace
{
namespace gfx = motor::graphics;
using backend_t = gfx::gen4::backend_t;
using frontend_t = gfx::gen4::frontend_ptr_t;
using color_t = motor::math::vec4f_t;

class msl_app : public motor::application::app
{
    gfx::state_object_t _state{ "screen" };
    gfx::geometry_object_t _quad;
    gfx::image_object_t _texture;
    gfx::msl_object_mtr_t _shader = nullptr;

    void_t on_init( void_t ) noexcept override
    {
        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "Textured quad - Motor shaders";
        create_window( window );

        _quad = shader_quad::make_quad( 0.5f );
        _texture = shader_quad::make_checkerboard();

        _shader = motor::shared( gfx::msl_object_t( "textured_quad" ) );
        _shader->add( gfx::msl_api_type::msl_4_0, R"(
            config textured_quad
            {
                vertex_shader
                {
                    in vec3_t pos : position ;
                    in vec2_t tx : texcoord0 ;

                    out vec4_t pos : position ;
                    out vec2_t tx : texcoord0 ;

                    void main()
                    {
                        out.pos = vec4_t( in.pos, 1.0 ) ;
                        out.tx = in.tx ;
                    }
                }

                pixel_shader
                {
                    in vec2_t tx : texcoord0 ;
                    out vec4_t color : color0 ;

                    tex2d_t u_tex ;
                    vec4_t u_color ;

                    void main()
                    {
                        out.color = texture( u_tex, in.tx ) ' u_color ;
                    }
                }
            }
        )" );

        _shader->link_geometry( _quad.name() );

        auto variables = motor::shared( gfx::variable_set_t() );
        variables->texture_variable( "u_tex" )->set( _texture.name() );
        variables->data_variable< color_t >( "u_color" )->set( color_t( 1.0f, 0.25f, 0.1f, 1.0f ) );

        _shader->add_variable_set( motor::move( variables ) );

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
        fe->configure< gfx::geometry_object_t >( &_quad );
        fe->configure< gfx::image_object_t >( &_texture );
        fe->configure< gfx::msl_object_t >( _shader );
    }

    void_t on_render( window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        fe->push( &_state );
        fe->render( _shader, {} );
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
    return motor::platform::global_t::create_and_exec< msl_app >();
}
