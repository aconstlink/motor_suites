#include <motor/platform/global.h>

#include <motor/graphics/object/geometry_object.h>
#include <motor/graphics/object/render_object.h>
#include <motor/graphics/object/shader_object.h>

#include <utility>

using namespace motor::core::types;

namespace
{
namespace gfx = motor::graphics;
using frontend_t = gfx::gen4::frontend_ptr_t;
using vec4_t = motor::math::vec4f_t;

class raw_pass_through_app : public motor::application::app
{
    gfx::geometry_object_t _geometry;
    gfx::shader_object_t _shader{ "pass_through" };
    gfx::render_object_t _draw{ "draw_quad" };

    void_t init_geometry( void_t )
    {
        struct vertex
        {
            vec4_t position;
            vec4_t color;
        };

        gfx::vertex_buffer_t vertices;
        vertices.add_layout_element(
            gfx::vertex_attribute::position, gfx::type::tfloat, gfx::type_struct::vec4 );
        vertices.add_layout_element(
            gfx::vertex_attribute::color0, gfx::type::tfloat, gfx::type_struct::vec4 );

        vertices.resize( 4 ).update< vertex >( []( vertex * const data, size_t const )
        {
            data[ 0 ] = { vec4_t( -0.5f, -0.5f, 0.0f, 1.0f ), vec4_t( 1.0f, 0.3f, 0.2f, 1.0f ) };
            data[ 1 ] = { vec4_t( -0.5f, 0.5f, 0.0f, 1.0f ), vec4_t( 0.25f, 0.8f, 0.5f, 1.0f ) };
            data[ 2 ] = { vec4_t( 0.5f, 0.5f, 0.0f, 1.0f ), vec4_t( 0.3f, 0.5f, 1.0f, 1.0f ) };
            data[ 3 ] = { vec4_t( 0.5f, -0.5f, 0.0f, 1.0f ), vec4_t( 1.0f, 0.8f, 0.2f, 1.0f ) };
        } );

        gfx::index_buffer_t indices;
        indices.set_layout_element( gfx::type::tuint )
            .resize( 6 )
            .update< uint_t >( []( uint_t * const data, size_t const )
        {
            data[ 0 ] = 0;
            data[ 1 ] = 1;
            data[ 2 ] = 2;

            data[ 3 ] = 0;
            data[ 4 ] = 2;
            data[ 5 ] = 3;
        } );

        _geometry = gfx::geometry_object_t(
            "quad", gfx::primitive_type::triangles, std::move( vertices ), std::move( indices ) );
    }

    static gfx::shader_set_t pass_through_glsl( motor::string_cref_t prefix )
    {
        gfx::shader_set_t shaders;

        shaders.set_vertex_shader( gfx::shader_t( prefix + R"(
            in vec4 in_pos;
            in vec4 in_color;

            out VS_GS_VERTEX
            {
                vec4 color;
            } vout;

            void main()
            {
                gl_Position = in_pos;
                vout.color = in_color;
            }
        )" ) );

        shaders.set_geometry_shader( gfx::shader_t( prefix + R"(
            layout( triangles ) in;
            layout( triangle_strip, max_vertices = 3 ) out;

            in VS_GS_VERTEX
            {
                vec4 color;
            } vin[];

            out GS_FS_VERTEX
            {
                vec4 color;
            } vout;

            void main()
            {
                for( int i = 0; i < gl_in.length(); ++i )
                {
                    vout.color = vin[i].color;
                    gl_Position = gl_in[i].gl_Position;
                    EmitVertex();
                }
                EndPrimitive();
            }
        )" ) );

        shaders.set_pixel_shader( gfx::shader_t( prefix + R"(
            in GS_FS_VERTEX
            {
                vec4 color;
            } fsin;

            layout( location = 0 ) out vec4 out_color;

            void main()
            {
                out_color = fsin.color;
            }
        )" ) );

        return shaders;
    }

    static gfx::shader_set_t pass_through_hlsl( void_t )
    {
        gfx::shader_set_t shaders;

        shaders.set_vertex_shader( gfx::shader_t( R"(
            struct VS_INPUT
            {
                float4 in_pos : POSITION;
                float4 in_color : COLOR;
            };

            struct VSGS_DATA
            {
                float4 pos : SV_POSITION;
                float4 col : COLOR;
            };

            VSGS_DATA VS( VS_INPUT input )
            {
                VSGS_DATA output = (VSGS_DATA)0;

                output.pos = input.in_pos;
                output.col = input.in_color;
                return output;
            }
        )" ) );

        shaders.set_geometry_shader( gfx::shader_t( R"(
            struct VSGS_DATA
            {
                float4 pos : SV_POSITION;
                float4 col : COLOR;
            };

            struct GSPS_DATA
            {
                float4 pos : SV_POSITION;
                float4 col : COLOR;
            };

            [maxvertexcount(3)]
            void GS( triangle VSGS_DATA input[3], inout TriangleStream<GSPS_DATA> tri_stream )
            {
                GSPS_DATA output;
                for( int i = 0; i < 3; ++i )
                {
                    output.pos = input[i].pos;
                    output.col = input[i].col;
                    tri_stream.Append( output );
                }
                tri_stream.RestartStrip();
            }
        )" ) );

        shaders.set_pixel_shader( gfx::shader_t( R"(
            struct GSPS_DATA
            {
                float4 pos : SV_POSITION;
                float4 col : COLOR;
            };

            float4 PS( GSPS_DATA input ) : SV_Target0
            {
                return input.col;
            }
        )" ) );

        return shaders;
    }

    void_t init_pass_through( void_t )
    {
        _shader.insert(
            gfx::shader_api_type::glsl_4_0, pass_through_glsl( "#version 400 core\n" ) );
        _shader.insert( gfx::shader_api_type::glsles_3_0,
            pass_through_glsl(
                "#version 320 es\nprecision highp float;\nprecision highp int;\n" ) );
        _shader.insert( gfx::shader_api_type::hlsl_5_0, pass_through_hlsl() );

        _shader.shader_bindings()
            .add_vertex_input_binding( gfx::vertex_attribute::position, "in_pos" )
            .add_vertex_input_binding( gfx::vertex_attribute::color0, "in_color" );
    }

    void_t on_init( void_t ) noexcept override
    {
        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "Geometry shader | Native pass-through";
        create_window( window );

        init_geometry();
        init_pass_through();

        _draw.link_geometry( _geometry.name() );
        _draw.link_shader( _shader.name() );
        _draw.add_variable_set( motor::shared( gfx::variable_set_t() ) );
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
        fe->configure< gfx::geometry_object_t >( &_geometry );
        fe->configure< gfx::shader_object_t >( &_shader );
        fe->configure< gfx::render_object_t >( &_draw );
    }

    void_t on_render( window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        fe->render( &_draw, {} );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< raw_pass_through_app >();
}
