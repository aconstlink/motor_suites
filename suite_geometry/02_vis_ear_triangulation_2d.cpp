#include <motor/platform/global.h>

#include <motor/geometry/simple_polygon.hpp>
#include <motor/gfx/primitive/primitive_render_2d.h>
#include <motor/math/camera/3d/orthographic_projection.hpp>
#include <motor/std/map>

#include <algorithm>
#include <utility>

using namespace motor::core::types;

namespace
{
using point_t = motor::math::vec2f_t;
using color_t = motor::math::vec4f_t;
using mouse_t = motor::controls::types::three_mouse_t;
using polygon_t = motor::geometry::simple_polygon< point_t >;

struct triangle_t
{
    point_t a;
    point_t b;
    point_t c;
};

triangle_t triangle_at( polygon_t const & mesh, size_t const first_edge )
{
    auto const edge = mesh.edge_at( first_edge );
    auto const next = mesh.edge_at( first_edge + 1 );

    return { mesh.point_at( edge.a ), mesh.point_at( edge.b ), mesh.point_at( next.b ) };
}

class triangulation_app : public motor::application::app
{
    motor::gfx::primitive_render_2d_t _renderer;
    window_id_t _canvas = size_t( -1 );
    point_t _size = point_t( 800.0f );
    bool_t _mouse_inside = false;
    point_t _cursor;

    polygon_t::points_t _points;
    polygon_t _triangles;
    polygon_t::points_t _centers;
    motor::vector< std::pair< size_t, size_t > > _neighbors;

    float_t _radius = 3.0f;
    bool_t _draw_outline = true;
    bool_t _draw_triangles = true;
    bool_t _draw_dual = false;
    bool_t _failed = false;

    bool_t closed( void_t ) const
    {
        return _triangles.num_edges() > 0;
    }

    bool_t near_start( void_t ) const
    {
        float_t const radius = _radius + 7.0f;
        return !_points.empty() && ( _points.front() - _cursor ).length2() <= radius * radius;
    }

    void_t clear_result( void_t )
    {
        _triangles.clear();
        _centers.clear();
        _neighbors.clear();
        _failed = false;
    }

    void_t build_dual_graph( void_t )
    {
        // Adjacent triangles traverse their common edge in opposite directions.
        using edge_t = std::pair< size_t, size_t >;
        motor::map< edge_t, size_t > owners;

        for( size_t i = 0; i < _triangles.num_edges(); i += 3 )
        {
            auto const [ a, b, c ] = triangle_at( _triangles, i );

            size_t const current = _centers.size();
            _centers.emplace_back( ( a + b + c ) / 3.0f );

            for( size_t j = i; j < i + 3; ++j )
            {
                auto const edge = _triangles.edge_at( j );
                auto const neighbor = owners.find( { edge.b, edge.a } );

                if( neighbor != owners.end() )
                {
                    _neighbors.emplace_back( neighbor->second, current );
                }
                else
                {
                    owners.emplace( edge_t{ edge.a, edge.b }, current );
                }
            }
        }
    }

    bool_t triangulate( void_t )
    {
        // Ear clipping expects a counterclockwise contour. Keep the click order for undo.
        float_t twice_area = 0.0f;

        for( size_t i = 0; i < _points.size(); ++i )
        {
            auto const & next = _points[ ( i + 1 ) % _points.size() ];
            twice_area += _points[ i ].cross_as_scalar( next );
        }

        if( twice_area == 0.0f )
        {
            return false;
        }

        auto contour = _points;

        if( twice_area < 0.0f )
        {
            std::reverse( contour.begin(), contour.end() );
        }

        auto const result = polygon_t( contour ).triangulate();

        if( result.num_edges() != 3 * ( _points.size() - 2 ) )
        {
            return false;
        }

        for( size_t i = 0; i < result.num_edges(); i += 3 )
        {
            auto const [ a, b, c ] = triangle_at( result, i );

            if( ( b - a ).cross_as_scalar( c - a ) <= 0.0f )
            {
                return false;
            }
        }

        _triangles = result;

        return true;
    }

    void_t on_init( void_t ) noexcept override
    {
        using generation = motor::application::graphics_generation;
        using window_t = motor::application::window_info_t;

        auto tools = window_t::create( 100, 100, 400, 400, generation::gen4_auto );
        tools.window_name = "Triangulation controls";
        create_window( tools );

        auto canvas = window_t::create(
            520, 100, int_t( _size.x() ), int_t( _size.y() ), generation::gen4_gl4 );
        canvas.window_name = "Ear clipping";
        _canvas = create_window( canvas );

        _renderer.init( "ear_clipping" );
    }

    void_t on_event( window_id_t const wid,
        motor::application::window_message_listener::state_vector_cref_t events ) noexcept override
    {
        if( events.close_changed )
        {
            close();
        }

        if( wid != _canvas )
        {
            return;
        }

        if( events.mouse_msg_changed )
        {
            _mouse_inside =
                events.mouse_msg.state != motor::application::mouse_message_t::state_type::leave;
        }

        auto const & resize = events.resize_msg;

        if( events.resize_changed && resize.resize && resize.w && resize.h )
        {
            _size = point_t( float_t( resize.w ), float_t( resize.h ) );
        }
    }

    void_t on_device( device_data_in_t data ) noexcept override
    {
        if( !_mouse_inside || !data.mouse || data.mouse_over_ui )
        {
            return;
        }

        mouse_t mouse( data.mouse );
        _cursor = ( mouse.get_local() - point_t( 0.5f ) ) * _size;

        if( mouse.is_released( mouse_t::button::right ) && !_points.empty() )
        {
            clear_result();
            _points.pop_back();
            return;
        }

        if( closed() || !mouse.is_released( mouse_t::button::left ) )
        {
            return;
        }

        if( near_start() )
        {
            if( _points.size() >= 3 )
            {
                _failed = !triangulate();
            }

            return;
        }

        _failed = false;
        _points.emplace_back( _cursor );
    }

    void_t draw_triangles( void_t )
    {
        color_t const fill( 0.15f, 0.45f, 0.8f, 0.5f );
        color_t const line( 0.2f, 0.8f, 1.0f, 1.0f );

        for( size_t i = 0; i < _triangles.num_edges(); i += 3 )
        {
            auto const [ a, b, c ] = triangle_at( _triangles, i );

            _renderer.draw_tri( 0, a, b, c, fill );
            _renderer.draw_line( 1, a, b, line );
            _renderer.draw_line( 1, b, c, line );
            _renderer.draw_line( 1, c, a, line );
        }
    }

    void_t draw_contour( void_t )
    {
        color_t const outline( 1.0f, 0.85f, 0.2f, 1.0f );
        color_t const highlight( 0.2f, 1.0f, 0.4f, 1.0f );

        for( size_t i = 0; i < _points.size(); ++i )
        {
            if( _draw_outline && ( i > 0 || closed() ) )
            {
                auto const & previous = i == 0 ? _points.back() : _points[ i - 1 ];
                _renderer.draw_line( 2, previous, _points[ i ], outline );
            }

            bool_t const start = i == 0 && !closed();
            bool_t const can_close = start && _points.size() >= 3 && _mouse_inside && near_start();
            auto const color = can_close ? highlight : outline;
            auto const radius = start ? _radius + 3.0f : _radius;

            _renderer.draw_circle( 1, 12, _points[ i ], radius, color, color );
        }

        if( !closed() && _mouse_inside )
        {
            if( _draw_outline && !_points.empty() )
            {
                _renderer.draw_line( 1, _points.back(), _cursor, outline );
            }

            _renderer.draw_circle( 1, 12, _cursor, _radius, highlight, highlight );
        }
    }

    void_t draw_dual_graph( void_t )
    {
        color_t const color( 1.0f, 0.45f, 0.35f, 1.0f );

        for( auto const & [ a, b ] : _neighbors )
        {
            _renderer.draw_line( 2, _centers[ a ], _centers[ b ], color );
        }

        for( auto const & center : _centers )
        {
            _renderer.draw_circle( 1, 12, center, _radius, color, color );
        }
    }

    void_t on_graphics( graphics_data_in_t ) noexcept override
    {
        if( _draw_triangles )
        {
            draw_triangles();
        }

        draw_contour();

        if( _draw_dual && closed() )
        {
            if( _centers.empty() )
            {
                build_dual_graph();
            }

            draw_dual_graph();
        }

        auto const projection =
            motor::math::m3d::orthographic< float_t >::create( _size.x(), _size.y(), 0, 100 );
        _renderer.set_view_proj( motor::math::mat4f_t::make_identity(), projection );
        _renderer.prepare_for_rendering();
    }

    void_t on_first_frame( window_id_t const wid, motor::graphics::gen4::frontend_ptr_t const fe,
        render_data_in_t ) noexcept override
    {
        if( wid == _canvas )
        {
            _renderer.configure( fe );
        }
    }

    void_t on_render( window_id_t const wid, motor::graphics::gen4::frontend_ptr_t const fe,
        render_data_in_t ) noexcept override
    {
        if( wid != _canvas )
        {
            return;
        }

        _renderer.prepare_for_rendering( fe );
        _renderer.render( fe, 0 );
        _renderer.render( fe, 1 );
        _renderer.render( fe, 2 );
        _renderer.render( fe, 3 );
    }

    bool_t on_tool( window_id_t const wid, tool_data_ref_t ) noexcept override
    {
        if( wid == _canvas )
        {
            return false;
        }

        if( ImGui::Begin( "Ear clipping" ) )
        {
            ImGui::TextUnformatted( "Left click to add points." );
            ImGui::TextUnformatted( "Click the first point to close." );
            ImGui::TextUnformatted( "Right click to undo the last point." );
            ImGui::Separator();

            ImGui::Text( "%zu points, %zu triangles", _points.size(), _triangles.num_edges() / 3 );

            if( _failed )
            {
                ImGui::TextWrapped(
                    "Triangulation failed. Check the outline for crossing or overlapping edges." );
            }

            if( ImGui::Button( "Reset" ) )
            {
                clear_result();
                _points.clear();
            }

            ImGui::Checkbox( "Draw outline", &_draw_outline );
            ImGui::Checkbox( "Draw triangles", &_draw_triangles );
            ImGui::Checkbox( "Draw dual graph", &_draw_dual );
            ImGui::SliderFloat( "Point radius", &_radius, 1.0f, 5.0f );
        }

        ImGui::End();
        return true;
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< triangulation_app >();
}
