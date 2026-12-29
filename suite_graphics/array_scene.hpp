#pragma once

#include <motor/geometry/3d/cube.h>
#include <motor/geometry/mesh/flat_tri_mesh.h>
#include <motor/geometry/mesh/tri_mesh.h>
#include <motor/graphics/object/array_object.h>
#include <motor/graphics/object/geometry_object.h>
#include <motor/graphics/object/state_object.h>
#include <motor/math/utility/3d/transformation.hpp>

#include <algorithm>
#include <cmath>

namespace array_scene
{
using namespace motor::core::types;
namespace gfx = motor::graphics;
using vec4_t = motor::math::vec4f_t;

constexpr size_t columns = 12;
constexpr size_t rows = 8;

// The vertex shader fetches two consecutive float4 values per cube.
struct cube_data
{
    vec4_t position_scale;
    vec4_t color;
};

inline gfx::geometry_object_t make_cubes( void_t )
{
    motor::geometry::tri_mesh_t mesh;
    motor::geometry::cube_t::make( &mesh, motor::geometry::cube_t::input_params() );

    motor::geometry::flat_tri_mesh_t cube;
    mesh.flatten( cube );

    motor::math::m3d::trafof_t orientation;
    orientation.rotate_by_axis_fl( motor::math::vec3f_t( 0.0f, 1.0f, 0.0f ), 0.65f );
    orientation.rotate_by_axis_fl( motor::math::vec3f_t( 1.0f, 0.0f, 0.0f ), 0.5f );
    auto const rotation = orientation.get_transformation();

    // Expand 12 triangles per cube so vertex_id / 36 selects the data record.
    // The fourth component stores a fixed brightness for each face.
    gfx::vertex_buffer_t vertices;
    vertices.add_layout_element(
        gfx::vertex_attribute::position, gfx::type::tfloat, gfx::type_struct::vec4 );
    vertices.resize( columns * rows * cube.indices.size() );

    vertices.update< vec4_t >( [ & ]( vec4_t * const data, size_t const count )
    {
        constexpr float_t brightness[] = { 0.74f, 1.0f, 0.74f, 1.0f, 0.48f, 0.48f };

        for( size_t i = 0; i < count; ++i )
        {
            size_t const index = i % cube.indices.size();
            auto const point = rotation * cube.get_vertex_position_3d( cube.indices[ index ] );

            data[ i ] = vec4_t( point, brightness[ index / 6 ] );
        }
    } );

    return gfx::geometry_object_t( "cubes", gfx::primitive_type::triangles, std::move( vertices ) );
}

inline gfx::array_object_t make_array( void_t )
{
    gfx::data_buffer_t buffer;
    buffer.add_layout_element( gfx::type::tfloat, gfx::type_struct::vec4 );
    buffer.add_layout_element( gfx::type::tfloat, gfx::type_struct::vec4 );
    buffer.resize( columns * rows );

    return gfx::array_object_t( "object_data", std::move( buffer ) );
}

inline void_t update_array(
    gfx::array_object_ref_t objects, float_t const time, float_t const aspect )
{
    float_t const spacing = std::min( 1.8f * aspect / float_t( columns ), 1.8f / float_t( rows ) );

    objects.data_buffer().update< cube_data >( [ & ]( cube_data * const data, size_t const count )
    {
        for( size_t i = 0; i < count; ++i )
        {
            float_t const x = float_t( i % columns ) - 0.5f * float_t( columns - 1 );
            float_t const y = float_t( i / columns ) - 0.5f * float_t( rows - 1 );
            float_t const wave = 0.5f + 0.5f * std::sin( time + 0.6f * x - 0.8f * y );
            float_t const scale = spacing * ( 0.31f + 0.26f * wave );

            data[ i ].position_scale =
                vec4_t( x * spacing / aspect, y * spacing, scale / aspect, scale );
            data[ i ].color = vec4_t( 0.16f + 0.83f * wave, 0.72f, 1.0f - 0.68f * wave, 1.0f );
        }
    } );
}

inline gfx::state_object_t make_state( void_t )
{
    gfx::render_state_sets_t state;
    state.depth_s.do_change = true;
    state.depth_s.ss.do_activate = true;
    state.depth_s.ss.do_depth_write = true;

    state.polygon_s.do_change = true;
    state.polygon_s.ss.do_activate = false;

    state.clear_s.do_change = true;
    state.clear_s.ss.do_activate = true;
    state.clear_s.ss.do_depth_clear = true;
    state.clear_s.ss.do_color_clear = true;
    state.clear_s.ss.clear_color = vec4_t( 0.03f, 0.04f, 0.065f, 1.0f );

    gfx::state_object_t result( "cube_states" );
    result.add_render_state_set( state );
    return result;
}
} // namespace array_scene
