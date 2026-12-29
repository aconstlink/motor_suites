#include <motor/platform/global.h>

#include <motor/graphics/object/shader_object.h>
#include <motor/graphics/object/render_object.h>
#include "array_scene.hpp"

using namespace motor::core::types;

namespace
{
namespace gfx = motor::graphics;
using frontend_t = gfx::gen4::frontend_ptr_t;

gfx::shader_set_t glsl_shaders( motor::string_in_t version )
{
    gfx::shader_set_t shaders;

    shaders.set_vertex_shader( gfx::shader_t( version + R"(
        #ifdef GL_ES
        precision highp samplerBuffer;
        #endif

        in vec4 in_pos;
        out vec4 vertex_color;

        uniform samplerBuffer u_data;

        void main()
        {
            int base = ( gl_VertexID / 36 ) * 2;
            vec4 placement = texelFetch( u_data, base );
            vec4 color = texelFetch( u_data, base + 1 );

            vec3 p = in_pos.xyz * placement.zww + vec3( placement.xy, 0.5 );
            gl_Position = vec4( p, 1.0 );
            vertex_color = vec4( color.rgb * in_pos.w, color.a );
        }
    )" ) );

    shaders.set_pixel_shader( gfx::shader_t( version + R"(
        #ifdef GL_ES
        precision highp float;
        #endif

        in vec4 vertex_color;
        out vec4 out_color;

        void main()
        {
            out_color = vertex_color;
        }
    )" ) );

    return shaders;
}

gfx::shader_set_t hlsl_shaders( void_t )
{
    gfx::shader_set_t shaders;

    shaders.set_vertex_shader( gfx::shader_t( R"(
        Buffer<float4> u_data : register( t0 );

        struct VS_OUTPUT
        {
            float4 pos : SV_POSITION;
            float4 color : COLOR0;
        };

        VS_OUTPUT VS( float4 in_pos : POSITION, uint id : SV_VertexID )
        {
            int base = ( id / 36 ) * 2;
            float4 placement = u_data.Load( base );
            float4 color = u_data.Load( base + 1 );

            VS_OUTPUT output;
            float3 p = in_pos.xyz * placement.zww + float3( placement.xy, 0.5 );
            output.pos = float4( p, 1.0 );
            output.color = float4( color.rgb * in_pos.w, color.a );
            return output;
        }
    )" ) );

    shaders.set_pixel_shader( gfx::shader_t( R"(
        float4 PS( float4 color : COLOR0 ) : SV_Target0
        {
            return color;
        }
    )" ) );

    return shaders;
}

class cube_app : public motor::application::app
{
    gfx::state_object_t _state;
    gfx::geometry_object_t _geometry;
    gfx::array_object_t _objects;
    gfx::shader_object_t _shader{ "array_shader" };
    gfx::render_object_t _draw{ "array_cubes" };

    float_t _time = 0.0f;
    float_t _aspect = 1.5f;

    void_t on_init( void_t ) noexcept override
    {
        auto window = motor::application::window_info_t::create(
            100, 100, 960, 640, motor::application::graphics_generation::gen4_auto );
        window.window_name = "Array object - native shaders";
        create_window( window );

        _state = array_scene::make_state();
        _geometry = array_scene::make_cubes();
        _objects = array_scene::make_array();

        _shader.insert( gfx::shader_api_type::glsl_4_0, glsl_shaders( "#version 140\n" ) );
        _shader.insert( gfx::shader_api_type::glsles_3_0, glsl_shaders( "#version 320 es\n" ) );
        _shader.insert( gfx::shader_api_type::hlsl_5_0, hlsl_shaders() );

        _shader.shader_bindings().add_vertex_input_binding(
            gfx::vertex_attribute::position, "in_pos" );

        _draw.link_geometry( "cubes" );
        _draw.link_shader( "array_shader" );

        auto variables = motor::shared( gfx::variable_set_t() );
        variables->array_variable( "u_data" )->set( _objects.name() );
        _draw.add_variable_set( motor::move( variables ) );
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
        fe->configure< gfx::shader_object_t >( &_shader );
        fe->configure< gfx::render_object_t >( &_draw );
    }

    void_t on_render( window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        fe->update( &_objects );

        fe->push( &_state );
        fe->render( &_draw, {} );
        fe->pop( gfx::gen4::backend_t::pop_type::render_state );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< cube_app >();
}
