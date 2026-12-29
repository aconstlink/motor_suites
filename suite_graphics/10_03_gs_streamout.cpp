#include <motor/platform/global.h>

#include <motor/graphics/object/geometry_object.h>
#include <motor/graphics/object/msl_object.h>
#include <motor/graphics/object/streamout_object.h>
#include <motor/tool/imgui/custom_widgets.h>

#include <utility>

using namespace motor::core::types;

namespace
{
namespace gfx = motor::graphics;
using frontend_t = gfx::gen4::frontend_ptr_t;
using render_detail_t = gfx::gen4::backend_t::render_detail_t;
using vec4_t = motor::math::vec4f_t;

class filtered_points_app : public motor::application::app
{
    gfx::geometry_object_t _points;
    gfx::streamout_object_t _stream;

    gfx::msl_object_mtr_t _filter = nullptr;
    gfx::msl_object_mtr_t _display = nullptr;
    motor::math::vec2f_t _direction{ -1.0f, 0.0f };

    static gfx::vertex_buffer_t make_layout( void_t )
    {
        gfx::vertex_buffer_t vertices;
        vertices.add_layout_element(
            gfx::vertex_attribute::position, gfx::type::tfloat, gfx::type_struct::vec4 );
        vertices.add_layout_element(
            gfx::vertex_attribute::color0, gfx::type::tfloat, gfx::type_struct::vec4 );

        return vertices;
    }

    void_t init_grid( void_t )
    {
        constexpr size_t side = 100;
        constexpr size_t count = side * side;

        struct vertex
        {
            vec4_t position;
            vec4_t color;
        };

        // One point can produce at most one record in the filtered buffer.
        _stream = gfx::streamout_object_t( "filtered_points", make_layout() );
        _stream.resize( count );

        auto vertices = make_layout();
        vertices.resize( count ).update< vertex >( []( vertex * const data, size_t const size )
        {
            for( size_t i = 0; i < size; ++i )
            {
                float_t const x = float_t( i % side ) / float_t( side ) - 0.5f;
                float_t const y = float_t( i / side ) / float_t( side ) - 0.5f;

                data[ i ] = { vec4_t( x, y, 0.0f, 1.0f ), vec4_t( 1.0f ) };
            }
        } );

        _points =
            gfx::geometry_object_t( "points", gfx::primitive_type::points, std::move( vertices ) );
    }

    void_t init_filter( void_t )
    {
        _filter = motor::shared( gfx::msl_object_t( "filter_points" ) );
        _filter->add( gfx::msl_api_type::msl_4_0, R"(
            config filter_points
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
                    out points[ max_verts = 1 ];

                    inout vec4_t pos : position;
                    inout vec4_t color : color;

                    vec2_t plane;

                    void main()
                    {
                        int_t i = 0;
                        float_t offset = dot( plane, in[i].pos.xy );

                        if( offset < 0.001 )
                        {
                            out.pos = in[i].pos;
                            out.pos.w = 0.0025;
                            out.color = vec4_t( 1.0, 0.3, 0.15, 1.0 ) ' in[i].color;

                            if( offset > -0.001 )
                            {
                                out.pos.w = 0.0045;
                                out.color = vec4_t( 0.1, 0.6, 1.0, 1.0 ) ' in[i].color;
                            }

                            emit_vertex();
                        }
                        end_primitive();
                    }
                }
            }
        )" );

        _filter->link_geometry( _points.name() );
        _filter->add_empty_variable_set();
    }

    void_t init_display( void_t )
    {
        _display = motor::shared( gfx::msl_object_t( "draw_filtered" ) );
        _display->add( gfx::msl_api_type::msl_4_0, R"(
            config draw_filtered
            {
                vertex_shader
                {
                    inout vec4_t pos : position;
                    inout vec4_t color : color;

                    uint_t vid : vertex_id;
                    data_buffer_t u_filtered;

                    out float_t scale;

                    void main()
                    {
                        int_t idx = vid;
                        vec4_t pos = fetch_data( u_filtered, idx * 2 );
                        vec4_t color = fetch_data( u_filtered, idx * 2 + 1 );

                        out.scale = pos.w;
                        out.pos = vec4_t( pos.xyz, 1.0 );
                        out.color = color ' in.color;
                    }
                }

                geometry_shader
                {
                    in points;
                    out triangles[ max_verts = 4 ];

                    inout vec4_t pos : position;
                    inout vec4_t color : color;
                    in float_t scale;

                    void main()
                    {
                        int_t i = 0;
                        vec2_t center = in[i].pos.xy;
                        float_t radius = in[i].scale;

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

        _display->link_geometry( _points.name(), _stream.name() );
        _display->add_empty_variable_set();

        auto * const vars = _display->borrow_variable_set( 0 ).vs;
        vars->array_variable_streamout( "u_filtered" )->set( _stream.name() );
    }

    void_t on_init( void_t ) noexcept override
    {
        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "Geometry shader | Streamout filter";
        create_window( window );

        init_grid();
        init_filter();
        init_display();
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t events ) noexcept override
    {
        if( events.close_changed )
        {
            close();
        }
    }

    void_t on_graphics( graphics_data_in_t ) noexcept override
    {
        auto * const vars = _filter->borrow_variable_set( 0 ).vs;
        vars->data_variable< motor::math::vec2f_t >( "plane" )->set( _direction );
    }

    void_t on_first_frame(
        window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        fe->configure< gfx::geometry_object_t >( &_points );
        fe->configure< gfx::streamout_object_t >( &_stream );
        fe->configure< gfx::msl_object_t >( _filter );
        fe->configure< gfx::msl_object_t >( _display );
    }

    void_t on_render( window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        if( fe->decode( _filter ).first != gfx::object_state::ready ||
            fe->decode( _display ).first != gfx::object_state::ready )
        {
            return;
        }

        fe->use( &_stream );
        fe->render( _filter, {} );
        fe->unuse( gfx::gen4::backend_t::unuse_type::streamout );

        // Draw only the surviving points. The vertex shader reads their records from u_filtered.
        render_detail_t draw;
        draw.use_streamout_count = true;
        fe->render( _display, draw );
    }

    bool_t on_tool( window_id_t const, tool_data_ref_t ) noexcept override
    {
        if( ImGui::Begin( "Point filter" ) )
        {
            motor::tool::custom_imgui_widgets::direction( "Plane normal", _direction );
        }
        ImGui::End();

        return true;
    }

    void_t on_shutdown( void_t ) noexcept override
    {
        motor::release( motor::move( _display ) );
        motor::release( motor::move( _filter ) );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< filtered_points_app >();
}
