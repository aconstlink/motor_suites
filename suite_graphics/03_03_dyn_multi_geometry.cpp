#include <motor/platform/global.h>

#include <motor/graphics/object/geometry_object.h>
#include <motor/graphics/object/msl_object.h>
#include <motor/graphics/object/state_object.h>

#include <motor/geometry/3d/cube.h>
#include <motor/geometry/mesh/flat_tri_mesh.h>
#include <motor/geometry/mesh/tri_mesh.h>
#include <motor/math/utility/constants.hpp>
#include <motor/math/utility/3d/transformation.hpp>

#include <cmath>

using namespace motor::core::types;

namespace
{
namespace gfx = motor::graphics;
using backend_t = gfx::gen4::backend_t;
using frontend_t = gfx::gen4::frontend_ptr_t;
using point_t = motor::math::vec3f_t;
using color_t = motor::math::vec4f_t;

struct vertex
{
    point_t position;
    color_t color;
};

gfx::geometry_object_t make_polygon(
    motor::string_in_t name, size_t const sides, color_t const & color )
{
    gfx::vertex_buffer_t vertices;
    vertices.add_layout_element(
        gfx::vertex_attribute::position, gfx::type::tfloat, gfx::type_struct::vec3 );
    vertices.add_layout_element(
        gfx::vertex_attribute::color0, gfx::type::tfloat, gfx::type_struct::vec4 );

    vertices.resize( sides + 1 )
        .update< vertex >( [ & ]( vertex * const data, size_t const )
    {
        data[ 0 ] = { point_t( 0.0f ), color_t( 1.0f ) };

        float_t const step = motor::math::constants< float_t >::pix2() / float_t( sides );

        for( size_t i = 0; i < sides; ++i )
        {
            float_t const angle = ( float_t( i ) + 0.5f ) * step;
            data[ i + 1 ] = { point_t( std::sin( angle ), std::cos( angle ), 0.0f ), color };
        }
    } );

    gfx::index_buffer_t indices;
    indices.set_layout_element( gfx::type::tuint );
    indices.resize( sides * 3 )
        .update< uint_t >( [ sides ]( uint_t * const data, size_t const )
    {
        for( size_t i = 0; i < sides; ++i )
        {
            data[ 3 * i ] = 0;
            data[ 3 * i + 1 ] = uint_t( i + 1 );
            data[ 3 * i + 2 ] = uint_t( ( i + 1 ) % sides + 1 );
        }
    } );

    return gfx::geometry_object_t(
        name, gfx::primitive_type::triangles, std::move( vertices ), std::move( indices ) );
}

gfx::geometry_object_t make_cube( void_t )
{
    motor::geometry::tri_mesh_t mesh;
    motor::geometry::cube_t::make( &mesh, {} );

    motor::geometry::flat_tri_mesh_t flat;
    mesh.flatten( flat );

    gfx::vertex_buffer_t vertices;
    vertices.add_layout_element(
        gfx::vertex_attribute::position, gfx::type::tfloat, gfx::type_struct::vec3 );
    vertices.add_layout_element(
        gfx::vertex_attribute::color0, gfx::type::tfloat, gfx::type_struct::vec4 );

    vertices.resize( flat.get_num_vertices() )
        .update< vertex >( [ & ]( vertex * const data, size_t const count )
    {
        for( size_t i = 0; i < count; ++i )
        {
            auto const normal = flat.get_vertex_normal_3d( i );
            auto const color = normal * 0.5f + point_t( 0.5f );

            data[ i ] = { flat.get_vertex_position_3d( i ), color_t( color, 1.0f ) };
        }
    } );

    gfx::index_buffer_t indices;
    indices.set_layout_element( gfx::type::tuint );
    indices.resize( flat.indices.size() )
        .update< uint_t >( [ & ]( uint_t * const data, size_t const count )
    {
        for( size_t i = 0; i < count; ++i )
        {
            data[ i ] = flat.indices[ i ];
        }
    } );

    return gfx::geometry_object_t(
        "cube", gfx::primitive_type::triangles, std::move( vertices ), std::move( indices ) );
}

class dynamic_geometry_app : public motor::application::app
{
    static constexpr size_t invalid = size_t( -1 );

    struct shape
    {
        gfx::geometry_object_t geometry;
        motor::math::m3d::trafof_t transform;
        bool_t enabled = true;

        size_t link = invalid;
        size_t variables = invalid;
    };

    gfx::state_object_t _state{ "screen" };
    gfx::msl_object_mtr_t _shader = nullptr;
    shape _shapes[ 3 ];

    void_t init_shapes( void_t )
    {
        _shapes[ 0 ].geometry = make_polygon( "square", 4, color_t( 1.0f, 0.15f, 0.12f, 1.0f ) );
        _shapes[ 1 ].geometry = make_polygon( "octagon", 8, color_t( 1.0f, 0.8f, 0.05f, 1.0f ) );
        _shapes[ 2 ].geometry = make_cube();

        _shapes[ 2 ].transform.rotate_by_axis_fl( point_t( 0.0f, 1.0f, 0.0f ), 0.65f );
        _shapes[ 2 ].transform.rotate_by_axis_fl( point_t( 1.0f, 0.0f, 0.0f ), 0.5f );

        for( size_t i = 0; i < 3; ++i )
        {
            auto & transform = _shapes[ i ].transform;
            transform.scale_fl( point_t( 0.3f, 0.4f, 0.3f ) );
            transform.translate_fl( point_t( ( float_t( i ) - 1.0f ) * 0.65f, 0.0f, 0.5f ) );
        }
    }

    void_t update_link( shape & item )
    {
        if( item.enabled && item.link == invalid )
        {
            item.link = _shader->link_geometry( item.geometry.name() );
            item.variables = _shader->add_empty_variable_set();

            // The first draw needs the transform even when a freed slot is reused.
            auto * const vars = _shader->borrow_variable_set( item.variables ).vs;
            vars->data_variable< motor::math::mat4f_t >( "world" )->set(
                item.transform.get_transformation() );
        }
        else if( !item.enabled && item.link != invalid )
        {
            _shader->unlink_geometry( item.link );
            _shader->drop_variable_set( item.variables );

            item.link = invalid;
            item.variables = invalid;
        }
    }

    void_t on_init( void_t ) noexcept override
    {
        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "Multiple geometries - dynamic links";
        create_window( window );

        init_shapes();

        _shader = motor::shared( gfx::msl_object_t( "colored_shapes" ) );
        _shader->add( gfx::msl_api_type::msl_4_0, R"(
            config colored_shapes
            {
                vertex_shader
                {
                    in vec3_t pos : position ;
                    in vec4_t color : color0 ;
                    out vec4_t pos : position ;
                    out vec4_t color : color0 ;

                    mat4_t world : world ;

                    void main()
                    {
                        out.pos = world * vec4_t( in.pos, 1.0 ) ;
                        out.color = in.color ;
                    }
                }

                pixel_shader
                {
                    in vec4_t color : color0 ;
                    out vec4_t color : color0 ;

                    void main()
                    {
                        out.color = in.color ;
                    }
                }
            }
        )" );

        gfx::render_state_sets_t state;
        state.depth_s.do_change = true;
        state.depth_s.ss.do_activate = true;
        state.depth_s.ss.do_depth_write = true;
        state.clear_s.do_change = true;
        state.clear_s.ss.do_activate = true;
        state.clear_s.ss.do_color_clear = true;
        state.clear_s.ss.do_depth_clear = true;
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

        for( auto & item : _shapes )
        {
            fe->configure< gfx::geometry_object_t >( &item.geometry );
        }

        fe->configure< gfx::msl_object_t >( _shader );
    }

    void_t on_render( window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        for( auto & item : _shapes )
        {
            update_link( item );
        }

        fe->push( &_state );

        for( auto const & item : _shapes )
        {
            if( item.link == invalid )
            {
                continue;
            }

            backend_t::render_detail_t detail;
            detail.geo = item.link;
            detail.varset = item.variables;

            fe->render( _shader, detail );
        }

        fe->pop( backend_t::pop_type::render_state );
    }

    bool_t on_tool( window_id_t const, tool_data_ref_t ) noexcept override
    {
        if( ImGui::Begin( "Geometry links" ) )
        {
            for( auto & item : _shapes )
            {
                ImGui::Checkbox( item.geometry.name().c_str(), &item.enabled );
            }
        }

        ImGui::End();
        return true;
    }

    void_t on_shutdown( void_t ) noexcept override
    {
        motor::release( motor::move( _shader ) );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< dynamic_geometry_app >();
}
