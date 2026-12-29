#include "shader_quad.hpp"

#include <motor/platform/global.h>

#include <motor/graphics/object/render_object.h>
#include <motor/graphics/object/shader_object.h>
#include <motor/graphics/object/state_object.h>

using namespace motor::core::types;

namespace
{
namespace gfx = motor::graphics;
using backend_t = gfx::gen4::backend_t;
using frontend_t = gfx::gen4::frontend_ptr_t;
using color_t = motor::math::vec4f_t;

gfx::shader_set_t glsl_shaders( motor::string_in_t version )
{
    gfx::shader_set_t shaders;

    shaders.set_vertex_shader( gfx::shader_t( version + R"(
        in vec3 in_pos;
        in vec2 in_tx;
        out vec2 uv;

        void main()
        {
            gl_Position = vec4( in_pos, 1.0 );
            uv = in_tx;
        }
    )" ) );

    shaders.set_pixel_shader( gfx::shader_t( version + R"(
        #ifdef GL_ES
        precision mediump float;
        #endif

        in vec2 uv;
        out vec4 out_color;

        uniform sampler2D u_tex;
        uniform vec4 u_color;

        void main()
        {
            out_color = texture( u_tex, uv ) * u_color;
        }
    )" ) );

    return shaders;
}

gfx::shader_set_t hlsl_shaders( void_t )
{
    gfx::shader_set_t shaders;

    shaders.set_vertex_shader( gfx::shader_t( R"(
        struct VS_OUTPUT
        {
            float4 pos : SV_POSITION;
            float2 uv : TEXCOORD0;
        };

        VS_OUTPUT VS( float3 in_pos : POSITION, float2 in_tx : TEXCOORD0 )
        {
            VS_OUTPUT output;
            output.pos = float4( in_pos, 1.0 );
            output.uv = in_tx;
            return output;
        }
    )" ) );

    shaders.set_pixel_shader( gfx::shader_t( R"(
        Texture2D u_tex : register( t0 );
        SamplerState smp_u_tex : register( s0 );
        float4 u_color;

        float4 PS( float2 uv : TEXCOORD0 ) : SV_Target
        {
            return u_tex.Sample( smp_u_tex, uv ) * u_color;
        }
    )" ) );

    return shaders;
}

class rendering_app : public motor::application::app
{
    gfx::state_object_t _state{ "screen" };
    gfx::geometry_object_t _quad;
    gfx::image_object_t _texture;
    gfx::shader_object_t _shader{ "textured_quad" };
    gfx::render_object_t _draw{ "draw_quad" };

    void_t on_init( void_t ) noexcept override
    {
        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "Textured quad - native shaders";
        create_window( window );

        _quad = shader_quad::make_quad( 0.5f );
        _texture = shader_quad::make_checkerboard();

        _shader.insert( gfx::shader_api_type::glsl_4_0, glsl_shaders( "#version 140\n" ) );
        _shader.insert( gfx::shader_api_type::glsles_3_0, glsl_shaders( "#version 300 es\n" ) );
        _shader.insert( gfx::shader_api_type::hlsl_5_0, hlsl_shaders() );

        _shader.shader_bindings()
            .add_vertex_input_binding( gfx::vertex_attribute::position, "in_pos" )
            .add_vertex_input_binding( gfx::vertex_attribute::texcoord0, "in_tx" );

        _draw.link_geometry( _quad.name() );
        _draw.link_shader( _shader.name() );

        auto variables = motor::shared( gfx::variable_set_t() );
        variables->texture_variable( "u_tex" )->set( _texture.name() );
        variables->data_variable< color_t >( "u_color" )->set( color_t( 1.0f, 0.25f, 0.1f, 1.0f ) );

        _draw.add_variable_set( motor::move( variables ) );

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
        fe->configure< gfx::shader_object_t >( &_shader );
        fe->configure< gfx::render_object_t >( &_draw );
    }

    void_t on_render( window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        fe->push( &_state );
        fe->render( &_draw, {} );
        fe->pop( backend_t::pop_type::render_state );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< rendering_app >();
}
