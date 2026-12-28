#include <motor/platform/global.h>

#include <motor/geometry/2d/convex_hull_2d.hpp>
#include <motor/gfx/primitive/primitive_render_2d.h>
#include <motor/math/camera/3d/orthographic_projection.hpp>
#include <motor/noise/method/value_noise.h>

using namespace motor::core::types;

namespace
{
using point_t = motor::math::vec2f_t;
using color_t = motor::math::vec4f_t;
using mouse_t = motor::controls::types::three_mouse_t;
using hull_t = motor::geometry::convex_hull_2d< float_t >;

class hull_app : public motor::application::app
{
    motor::gfx::primitive_render_2d_t _renderer;
    window_id_t _canvas = size_t( -1 );
    point_t _size = point_t( 800.0f );
    bool_t _mouse_inside = false;

    // Two lattice entries per point, including at the slider maximum of 1000.
    motor::noise::value_noise_t _noise{ 727439126, 11, 2 };
    hull_t::points_t _points;
    hull_t _hull;
    size_t _dragged = size_t( -1 );

    bool_t _triangle = false;
    int_t _count = 170;
    float_t _spread = 0.25f;
    float_t _radius = 2.0f;
    bool_t _index_colors = false;

    void_t generate_points( void_t )
    {
        _dragged = size_t( -1 );
        auto const extent = _size * _spread;

        if( _triangle )
        {
            // The fourth point lies on the bottom edge.
            _points = { -extent, point_t( extent.x(), -extent.y() ), point_t( 0.0f, extent.y() ),
                point_t( 0.0f, -extent.y() ) };
        }
        else
        {
            _points.resize( _count );

            for( uint_t i = 0; i < _points.size(); ++i )
            {
                auto const x = _noise.lattice( 2 * i );
                auto const y = _noise.lattice( 2 * i + 1 );

                _points[ i ] = point_t( x, y ) * extent;
            }
        }

        _hull.construct( _points );
    }

    size_t pick_point( point_t const & cursor ) const
    {
        size_t closest = size_t( -1 );
        float_t const radius = _radius + 7.0f;
        float_t distance = radius * radius;

        for( size_t i = 0; i < _points.size(); ++i )
        {
            auto const d = ( _points[ i ] - cursor ).length2();

            if( d <= distance )
            {
                closest = i;
                distance = d;
            }
        }

        return closest;
    }

    void_t on_init( void_t ) noexcept override
    {
        using generation = motor::application::graphics_generation;
        using window_t = motor::application::window_info_t;

        auto tools = window_t::create( 100, 100, 400, 400, generation::gen4_auto );
        tools.window_name = "Convex hull controls";
        create_window( tools );

        auto canvas = window_t::create(
            520, 100, int_t( _size.x() ), int_t( _size.y() ), generation::gen4_gl4 );
        canvas.window_name = "Convex hull";
        _canvas = create_window( canvas );

        _renderer.init( "convex_hull" );
        generate_points();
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

            if( !_mouse_inside )
            {
                _dragged = size_t( -1 );
            }
        }

        auto const & resize = events.resize_msg;

        if( events.resize_changed && resize.resize && resize.w && resize.h )
        {
            point_t const size( float_t( resize.w ), float_t( resize.h ) );

            if( !_size.equal( size ).all() )
            {
                _size = size;
                generate_points();
            }
        }
    }

    void_t on_device( device_data_in_t data ) noexcept override
    {
        if( !_mouse_inside || !data.mouse || data.mouse_over_ui )
        {
            _dragged = size_t( -1 );
            return;
        }

        mouse_t mouse( data.mouse );
        auto const cursor = ( mouse.get_local() - point_t( 0.5f ) ) * _size;

        if( mouse.is_pressed( mouse_t::button::left ) )
        {
            _dragged = pick_point( cursor );
        }
        else if( !mouse.is_pressing( mouse_t::button::left ) )
        {
            _dragged = size_t( -1 );
        }

        if( _dragged == size_t( -1 ) )
        {
            return;
        }

        // Skip stationary input and prevent coincident points while dragging.
        for( auto const & point : _points )
        {
            if( ( point - cursor ).length2() < 0.0001f )
            {
                return;
            }
        }

        // Motor computes the hull on a copy, so the selected index stays stable.
        _points[ _dragged ] = cursor;
        _hull.construct( _points );
    }

    void_t on_graphics( graphics_data_in_t ) noexcept override
    {
        using circle_t = motor::gfx::primitive_render_2d_t::circle_t;
        auto const & hull = _hull.get_points();

        _renderer.draw_circles( 0, 12, _points.size(), [ & ]( size_t const i )
        {
            float_t const t = float_t( i ) / float_t( _points.size() );
            auto const color =
                _index_colors ? color_t( t, t, t, 1.0f ) : color_t( 0.4f, 0.7f, 1.0f, 1.0f );

            return circle_t{ _points[ i ], _radius, color, color };
        } );

        color_t const edge_color( 1.0f, 0.85f, 0.2f, 1.0f );

        for( size_t i = 0; i < hull.size(); ++i )
        {
            auto const & next = hull[ ( i + 1 ) % hull.size() ];
            _renderer.draw_line( 1, hull[ i ], next, edge_color );
        }

        if( !_index_colors )
        {
            _renderer.draw_circles( 2, 12, hull.size(), [ & ]( size_t const i )
            {
                color_t const color =
                    i == 0 ? color_t( 0.2f, 1.0f, 0.4f, 1.0f ) : color_t( 1.0f, 0.3f, 0.2f, 1.0f );
                return circle_t{ hull[ i ], _radius * 2.0f, color, color };
            } );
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
    }

    bool_t on_tool( window_id_t const wid, tool_data_ref_t ) noexcept override
    {
        if( wid == _canvas )
        {
            return false;
        }

        if( ImGui::Begin( "Convex hull" ) )
        {
            ImGui::TextUnformatted( "Drag a point in the drawing window." );
            ImGui::Text( "%zu points on the hull", _hull.get_points().size() );
            ImGui::Separator();

            bool_t regenerate = ImGui::Checkbox( "Triangle with edge midpoint", &_triangle );

            if( !_triangle )
            {
                regenerate |= ImGui::SliderInt( "Points", &_count, 10, 1000 );
            }

            regenerate |= ImGui::SliderFloat( "Spread", &_spread, 0.1f, 0.5f );

            if( regenerate )
            {
                generate_points();
            }

            ImGui::SliderFloat( "Point radius", &_radius, 1.0f, 5.0f );
            ImGui::Checkbox( "Color by point index", &_index_colors );
        }

        ImGui::End();
        return true;
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< hull_app >();
}
