#include <motor/platform/global.h>

#include <motor/graphics/object/geometry_object.h>
#include <motor/graphics/object/msl_object.h>

#include <utility>

using namespace motor::core::types;

namespace
{
namespace gfx = motor::graphics;
using frontend_t = gfx::gen4::frontend_ptr_t;
using vec4_t = motor::math::vec4f_t;

class generate_quads_app : public motor::application::app
{
    gfx::geometry_object_t _geometry;
    gfx::msl_object_mtr_t _shader = nullptr;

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

        _geometry =
            gfx::geometry_object_t( "points", gfx::primitive_type::points, std::move( vertices ) );
    }

    void_t init_shader( void_t )
    {
        _shader = motor::shared( gfx::msl_object_t( "generate_quads" ) );
        _shader->add( gfx::msl_api_type::msl_4_0, R"(
            config generate_quads
            {
                vertex_shader
                {
                    inout vec4_t pos : position;
                    inout vec4_t color : color;

                    void main()
                    {
                        out.pos = in.pos;
                        out.color = in.color;
                    }
                }

                geometry_shader
                {
                    in points;
                    out triangles[ max_verts = 4 ];

                    inout vec4_t pos : position;
                    inout vec4_t color : color;

                    void main()
                    {
                        int_t i = 0;
                        vec2_t center = in[i].pos.xy;
                        float_t radius = 0.25;

                        out.pos = vec4_t( center + vec2_t( -radius, -radius ), 0.0, 1.0 );
                        out.color = in[i].color;
                        emit_vertex();

                        out.pos = vec4_t( center + vec2_t( -radius, radius ), 0.0, 1.0 );
                        out.color = in[i].color;
                        emit_vertex();

                        out.pos = vec4_t( center + vec2_t( radius, -radius ), 0.0, 1.0 );
                        out.color = in[i].color;
                        emit_vertex();

                        out.pos = vec4_t( center + vec2_t( radius, radius ), 0.0, 1.0 );
                        out.color = in[i].color;
                        emit_vertex();

                        end_primitive();
                    }
                }

                pixel_shader
                {
                    inout vec4_t color : color;

                    void main()
                    {
                        out.color = in.color;
                    }
                }
            }
        )" );

        _shader->link_geometry( _geometry.name() );
        _shader->add_empty_variable_set();
    }

    void_t on_init( void_t ) noexcept override
    {
        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "Geometry shader | Quads from points";
        create_window( window );

        init_geometry();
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
        fe->configure< gfx::geometry_object_t >( &_geometry );
        fe->configure< gfx::msl_object_t >( _shader );
    }

    void_t on_render( window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        fe->render( _shader, {} );
    }

    void_t on_shutdown( void_t ) noexcept override
    {
        motor::release( motor::move( _shader ) );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< generate_quads_app >();
}
