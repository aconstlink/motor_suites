#include <motor/platform/global.h>

#include <motor/graphics/object/shader_object.h>
#include <motor/graphics/object/render_object.h>

#include "shader_quad.hpp"
#include "texture_array.hpp"

using namespace motor::core::types;

namespace
{
namespace gfx = motor::graphics;
using frontend_t = gfx::gen4::frontend_ptr_t;

gfx::shader_set_t glsl_shaders( motor::string_in_t version )
{
    gfx::shader_set_t shaders;

    shaders.set_vertex_shader( gfx::shader_t( version + R"(
        in vec3 in_pos;
        in vec2 in_tx;
        out vec2 uv;

        uniform int u_panel;

        void main()
        {
            float offset = float( u_panel ) - 0.5;
            gl_Position = vec4( in_pos.xy * vec2( 0.44, 0.88 ) + vec2( offset, 0.0 ), 0.0, 1.0 );
            uv = in_tx;
        }
    )" ) );

    shaders.set_pixel_shader( gfx::shader_t( version + R"(
        #ifdef GL_ES
        precision highp float;
        precision highp int;
        precision highp sampler2DArray;
        #endif

        in vec2 uv;
        out vec4 out_color;

        uniform sampler2DArray u_tex;
        uniform int u_panel;
        uniform int u_layer;

        void main()
        {
            vec2 coords = uv;
            int layer = u_layer;

            if( u_panel == 0 )
            {
                layer = int( dot( floor( uv * 2.0 ), vec2( 1.0, 2.0 ) ) );
                coords = fract( uv * 2.0 );
            }

            out_color = texture( u_tex, vec3( coords, float( layer ) ) );
        }
    )" ) );

    return shaders;
}

gfx::shader_set_t hlsl_shaders( void_t )
{
    gfx::shader_set_t shaders;

    shaders.set_vertex_shader( gfx::shader_t( R"(
        int u_panel;

        struct VS_OUTPUT
        {
            float4 pos : SV_POSITION;
            float2 uv : TEXCOORD0;
        };

        VS_OUTPUT VS( float3 in_pos : POSITION, float2 in_tx : TEXCOORD0 )
        {
            VS_OUTPUT output;
            float offset = float( u_panel ) - 0.5;
            output.pos = float4( in_pos.xy * float2( 0.44, 0.88 ) + float2( offset, 0.0 ), 0.0, 1.0 );
            output.uv = in_tx;
            return output;
        }
    )" ) );

    shaders.set_pixel_shader( gfx::shader_t( R"(
        Texture2DArray u_tex : register( t0 );
        SamplerState smp_u_tex : register( s0 );
        int u_panel;
        int u_layer;

        float4 PS( float2 uv : TEXCOORD0 ) : SV_Target0
        {
            float2 coords = uv;
            int layer = u_layer;

            if( u_panel == 0 )
            {
                layer = int( dot( floor( uv * 2.0 ), float2( 1.0, 2.0 ) ) );
                coords = frac( uv * 2.0 );
            }

            return u_tex.Sample( smp_u_tex, float3( coords, float( layer ) ) );
        }
    )" ) );

    return shaders;
}

class texture_app : public motor::application::app
{
    gfx::geometry_object_t _quad;
    gfx::image_object_t _texture;
    gfx::shader_object_t _shader{ "array_shader" };
    gfx::render_object_t _draw{ "texture_panels" };

    int_t _layer = 0;

    void_t on_init( void_t ) noexcept override
    {
        if( !texture_array::load( _texture ) )
        {
            close();
            return;
        }

        auto window = motor::application::window_info_t::create(
            100, 100, 1024, 512, motor::application::graphics_generation::gen4_auto );
        window.window_name = "Texture array - native shaders";
        create_window( window );

        _quad = shader_quad::make_quad( 1.0f );

        _shader.insert( gfx::shader_api_type::glsl_4_0, glsl_shaders( "#version 140\n" ) );
        _shader.insert( gfx::shader_api_type::glsles_3_0, glsl_shaders( "#version 300 es\n" ) );
        _shader.insert( gfx::shader_api_type::hlsl_5_0, hlsl_shaders() );

        _shader.shader_bindings()
            .add_vertex_input_binding( gfx::vertex_attribute::position, "in_pos" )
            .add_vertex_input_binding( gfx::vertex_attribute::texcoord0, "in_tx" );

        _draw.link_geometry( _quad.name() );
        _draw.link_shader( "array_shader" );

        // Both panels sample the same texture. Only the right one follows the slider.
        for( int_t panel = 0; panel < 2; ++panel )
        {
            auto variables = motor::shared( gfx::variable_set_t() );
            variables->texture_variable( "u_tex" )->set( _texture.name() );
            variables->data_variable< int_t >( "u_panel" )->set( panel );
            variables->data_variable< int_t >( "u_layer" )->set( _layer );

            _draw.add_variable_set( motor::move( variables ) );
        }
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
        fe->configure< gfx::geometry_object_t >( &_quad );
        fe->configure< gfx::image_object_t >( &_texture );
        fe->configure< gfx::shader_object_t >( &_shader );
        fe->configure< gfx::render_object_t >( &_draw );
    }

    void_t on_render( window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        gfx::gen4::backend_t::render_detail_t detail;
        for( size_t panel = 0; panel < 2; ++panel )
        {
            detail.varset = panel;
            fe->render( &_draw, detail );
        }
    }

    bool_t on_tool( window_id_t const, tool_data_ref_t ) noexcept override
    {
        if( ImGui::Begin( "Texture array" ) )
        {
            int_t const last = int_t( _texture.image().get_dims().z() ) - 1;
            if( ImGui::SliderInt( "Right panel layer", &_layer, 0, last ) )
            {
                auto const selected = _draw.borrow_variable_set( 1 );
                selected.vs->data_variable< int_t >( "u_layer" )->set( _layer );
            }
        }
        ImGui::End();

        return true;
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< texture_app >();
}
