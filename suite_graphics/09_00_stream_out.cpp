#include <motor/platform/global.h>

#include <motor/graphics/object/geometry_object.h>
#include <motor/graphics/object/render_object.h>
#include <motor/graphics/object/shader_object.h>
#include <motor/graphics/object/streamout_object.h>

#include <utility>

using namespace motor::core::types;

namespace
{
namespace gfx = motor::graphics;
using frontend_t = gfx::gen4::frontend_ptr_t;
using render_detail_t = gfx::gen4::backend_t::render_detail_t;
using vec4_t = motor::math::vec4f_t;

class feedback_vertices_app : public motor::application::app
{
    gfx::geometry_object_t _geometry;
    gfx::streamout_object_t _stream;
    bool_t _has_feedback = false;

    gfx::shader_object_t _update_shader{ "update" };
    gfx::shader_object_t _display_shader{ "display" };
    gfx::render_object_t _update{ "update_stream" };
    gfx::render_object_t _display{ "display_stream" };

    static gfx::vertex_buffer_t make_layout( void_t )
    {
        gfx::vertex_buffer_t vertices;
        vertices.add_layout_element(
            gfx::vertex_attribute::position, gfx::type::tfloat, gfx::type_struct::vec4 );
        vertices.add_layout_element(
            gfx::vertex_attribute::color0, gfx::type::tfloat, gfx::type_struct::vec4 );

        return vertices;
    }

    void_t init_geometry( void_t )
    {
        struct vertex
        {
            vec4_t position;
            vec4_t color;
        };

        auto vertices = make_layout();
        vertices.resize( 4 ).update< vertex >( []( vertex * const data, size_t const )
        {
            data[ 0 ] = { vec4_t( -0.5f, -0.5f, 0.0f, 1.0f ), vec4_t( 1.0f ) };
            data[ 1 ] = { vec4_t( -0.5f, 0.5f, 0.0f, 1.0f ), vec4_t( 1.0f ) };
            data[ 2 ] = { vec4_t( 0.5f, 0.5f, 0.0f, 1.0f ), vec4_t( 1.0f ) };
            data[ 3 ] = { vec4_t( 0.5f, -0.5f, 0.0f, 1.0f ), vec4_t( 1.0f ) };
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

        _stream = gfx::streamout_object_t( "feedback", make_layout() );
        _stream.resize( 6 );
    }

    static gfx::shader_set_t update_glsl( motor::string_cref_t prefix )
    {
        gfx::shader_set_t shaders;

        shaders.set_vertex_shader( gfx::shader_t( prefix + R"(
            in vec4 in_pos;
            in vec4 in_color;

            out vec4 out_pos;
            out vec4 out_col;

            uniform float u_angle;

            void main()
            {
                float c = cos( u_angle );
                float s = sin( u_angle );

                out_pos = vec4( c * in_pos.x - s * in_pos.y, s * in_pos.x + c * in_pos.y, 0.0, 1.0 );
                out_col = in_color * vec4( 1.0, 1.0, 0.0, 1.0 );
            }
        )" ) );

        return shaders;
    }

    static gfx::shader_set_t update_hlsl( void_t )
    {
        gfx::shader_set_t shaders;

        shaders.set_vertex_shader( gfx::shader_t( R"(
            cbuffer ConstantBuffer : register( b0 )
            {
                float u_angle;
            }

            struct VS_INPUT
            {
                float4 in_pos : POSITION;
                float4 in_color : COLOR;
            };

            struct VS_OUTPUT
            {
                float4 out_pos : SV_POSITION;
                float4 out_col : COLOR;
            };

            VS_OUTPUT VS( VS_INPUT input )
            {
                VS_OUTPUT output = (VS_OUTPUT)0;
                float c = cos( u_angle );
                float s = sin( u_angle );

                output.out_pos = float4( c * input.in_pos.x - s * input.in_pos.y,
                    s * input.in_pos.x + c * input.in_pos.y, 0.0, 1.0 );
                output.out_col = input.in_color * float4( 1.0, 1.0, 0.0, 1.0 );

                return output;
            }
        )" ) );

        return shaders;
    }

    void_t init_update( void_t )
    {
        _update_shader.insert(
            gfx::shader_api_type::glsl_4_0, update_glsl( "#version 400 core\n" ) );
        _update_shader.insert( gfx::shader_api_type::glsles_3_0,
            update_glsl( "#version 320 es\nprecision highp float;\nprecision highp int;\n" ) );
        _update_shader.insert( gfx::shader_api_type::hlsl_5_0, update_hlsl() );

        _update_shader.shader_bindings()
            .add_vertex_input_binding( gfx::vertex_attribute::position, "in_pos" )
            .add_vertex_input_binding( gfx::vertex_attribute::color0, "in_color" )
            .add_vertex_output_binding( gfx::vertex_attribute::position, "out_pos" )
            .add_vertex_output_binding( gfx::vertex_attribute::color0, "out_col" );

        _update_shader.set_streamout_mode( gfx::streamout_mode::interleaved );
    }

    static gfx::shader_set_t display_glsl( motor::string_cref_t prefix )
    {
        gfx::shader_set_t shaders;

        shaders.set_vertex_shader( gfx::shader_t( prefix + R"(
            in vec4 in_pos;
            in vec4 in_color;
            out vec4 var_color;

            void main()
            {
                var_color = in_color;
                gl_Position = in_pos * vec4( 0.8, 0.8, 1.0, 1.0 );
            }
        )" ) );

        shaders.set_pixel_shader( gfx::shader_t( prefix + R"(
            in vec4 var_color;
            layout( location = 0 ) out vec4 out_color;

            void main()
            {
                out_color = var_color;
            }
        )" ) );

        return shaders;
    }

    static gfx::shader_set_t display_hlsl( void_t )
    {
        gfx::shader_set_t shaders;

        shaders.set_vertex_shader( gfx::shader_t( R"(
            struct VS_INPUT
            {
                float4 in_pos : POSITION;
                float4 in_color : COLOR;
            };

            struct VS_OUTPUT
            {
                float4 pos : SV_POSITION;
                float4 col : COLOR;
            };

            VS_OUTPUT VS( VS_INPUT input )
            {
                VS_OUTPUT output = (VS_OUTPUT)0;

                output.pos = input.in_pos * float4( 0.8, 0.8, 1.0, 1.0 );
                output.col = input.in_color;
                return output;
            }
        )" ) );

        shaders.set_pixel_shader( gfx::shader_t( R"(
            struct VS_OUTPUT
            {
                float4 pos : SV_POSITION;
                float4 col : COLOR;
            };

            float4 PS( VS_OUTPUT input ) : SV_Target0
            {
                return input.col;
            }
        )" ) );

        return shaders;
    }

    void_t init_display( void_t )
    {
        _display_shader.insert(
            gfx::shader_api_type::glsl_4_0, display_glsl( "#version 400 core\n" ) );
        _display_shader.insert( gfx::shader_api_type::glsles_3_0,
            display_glsl( "#version 320 es\nprecision highp float;\nprecision highp int;\n" ) );
        _display_shader.insert( gfx::shader_api_type::hlsl_5_0, display_hlsl() );

        _display_shader.shader_bindings()
            .add_vertex_input_binding( gfx::vertex_attribute::position, "in_pos" )
            .add_vertex_input_binding( gfx::vertex_attribute::color0, "in_color" );
    }

    void_t on_init( void_t ) noexcept override
    {
        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "Streamout | Geometry feedback";
        create_window( window );

        init_geometry();
        init_update();
        init_display();

        _update.link_geometry( _geometry.name(), _stream.name() );
        _update.link_shader( _update_shader.name() );
        _update.add_variable_set( motor::shared( gfx::variable_set_t() ) );

        _display.link_geometry( _geometry.name(), _stream.name() );
        _display.link_shader( _display_shader.name() );
        _display.add_variable_set( motor::shared( gfx::variable_set_t() ) );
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
        auto * const vars = _update.borrow_variable_set( 0 ).vs;
        vars->data_variable< float_t >( "u_angle" )->set( data.sec_dt * 0.8f );
    }

    void_t on_first_frame(
        window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        fe->configure< gfx::geometry_object_t >( &_geometry );
        fe->configure< gfx::streamout_object_t >( &_stream );
        fe->configure< gfx::shader_object_t >( &_update_shader );
        fe->configure< gfx::shader_object_t >( &_display_shader );
        fe->configure< gfx::render_object_t >( &_update );
        fe->configure< gfx::render_object_t >( &_display );
    }

    void_t on_render( window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        // Seed the stream from the geometry once. Each subsequent update reads the previous result.
        render_detail_t update;
        update.feed_from_streamout = _has_feedback;

        fe->use( &_stream );
        fe->render( &_update, update );
        fe->unuse( gfx::gen4::backend_t::unuse_type::streamout );
        _has_feedback = true;

        // Draw the original quad and the transformed vertices for comparison.
        fe->render( &_display, {} );

        render_detail_t feedback;
        feedback.feed_from_streamout = true;
        fe->render( &_display, feedback );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< feedback_vertices_app >();
}
