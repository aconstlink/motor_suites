#include "shader_quad.hpp"

#include <motor/platform/global.h>

#include <motor/graphics/object/framebuffer_object.h>
#include <motor/graphics/object/msl_object.h>
#include <motor/graphics/object/state_object.h>

using namespace motor::core::types;

namespace
{
namespace gfx = motor::graphics;
using backend_t = gfx::gen4::backend_t;
using frontend_t = gfx::gen4::frontend_ptr_t;
using color_t = motor::math::vec4f_t;

class framebuffer_app : public motor::application::app
{
    gfx::state_object_t _screen{ "screen" };
    gfx::state_object_t _scene{ "scene" };
    gfx::framebuffer_object_t _target{ "scene_target" };
    gfx::geometry_object_t _quad;
    gfx::image_object_t _texture;
    gfx::msl_object_mtr_t _shader = nullptr;

    void_t init_passes( void_t )
    {
        gfx::render_state_sets_t state;
        state.depth_s.do_change = true;
        state.depth_s.ss.do_activate = false;
        state.clear_s.do_change = true;
        state.clear_s.ss.do_activate = true;
        state.clear_s.ss.do_color_clear = true;
        state.clear_s.ss.clear_color = color_t( 0.06f, 0.08f, 0.12f, 1.0f );

        _screen.add_render_state_set( state );

        uint_t constexpr width = 800;
        uint_t constexpr height = 600;
        _target.set_target( gfx::color_target_type::rgba_uint_8, 1 ).resize( width, height );

        state.view_s.do_change = true;
        state.view_s.ss.do_activate = true;
        state.view_s.ss.vp = motor::math::vec4ui_t( 0, 0, width, height );
        state.clear_s.ss.clear_color = color_t( 0.12f, 0.45f, 0.48f, 1.0f );

        _scene.add_render_state_set( state );
    }

    void_t init_shader( void_t )
    {
        _shader = motor::shared( gfx::msl_object_t( "framebuffer_quad" ) );
        _shader->add( gfx::msl_api_type::msl_4_0, R"(
            config framebuffer_quad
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
                    float_t from_target ;

                    void main()
                    {
                        if( from_target > 0.5 )
                        {
                            out.color = rt_texture( u_tex, in.tx ) ;
                        }
                        else
                        {
                            out.color = texture( u_tex, in.tx ) ' vec4_t( 1.0, 0.25, 0.1, 1.0 ) ;
                        }
                    }
                }
            }
        )" );

        _shader->link_geometry( _quad.name() );

        auto source = motor::shared( gfx::variable_set_t() );
        source->texture_variable( "u_tex" )->set( _texture.name() );
        source->data_variable< float_t >( "from_target" )->set( 0.0f );
        _shader->add_variable_set( motor::move( source ) );

        auto result = motor::shared( gfx::variable_set_t() );
        result->texture_variable( "u_tex" )->set( _target.name() + ".0" );
        result->data_variable< float_t >( "from_target" )->set( 1.0f );
        _shader->add_variable_set( motor::move( result ) );
    }

    void_t on_init( void_t ) noexcept override
    {
        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "Rendering into a framebuffer";
        create_window( window );

        _quad = shader_quad::make_quad( 0.5f );
        _texture = shader_quad::make_checkerboard();

        init_passes();
        init_shader();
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
        fe->configure< gfx::state_object_t >( &_scene );
        fe->configure< gfx::state_object_t >( &_screen );
        fe->configure< gfx::geometry_object_t >( &_quad );
        fe->configure< gfx::image_object_t >( &_texture );
        fe->configure< gfx::framebuffer_object_t >( &_target );
        fe->configure< gfx::msl_object_t >( _shader );
    }

    void_t on_render( window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        backend_t::render_detail_t detail;

        // Draw the checkerboard into the first color attachment.
        detail.varset = 0;
        fe->use( &_target );
        fe->push( &_scene );
        fe->render( _shader, detail );
        fe->pop( backend_t::pop_type::render_state );
        fe->unuse( backend_t::unuse_type::framebuffer );

        // Sample that attachment on the same quad in the window.
        detail.varset = 1;
        fe->push( &_screen );
        fe->render( _shader, detail );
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
    return motor::platform::global_t::create_and_exec< framebuffer_app >();
}
