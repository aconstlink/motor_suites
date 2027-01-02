// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include <motor/geometry/3d/cube.h>
#include <motor/geometry/3d/tetra.h>
#include <motor/geometry/mesh/flat_tri_mesh.h>
#include <motor/geometry/mesh/polygon_mesh.h>
#include <motor/geometry/mesh/tri_mesh.h>
#include <motor/graphics/object/geometry_object.h>

namespace scene_geometry
{
using namespace motor::core::types;

inline motor::graphics::geometry_object_t make_geometry(
    motor::string_in_t name, motor::geometry::flat_tri_mesh_cref_t mesh )
{
    struct vertex
    {
        motor::math::vec3f_t position;
        motor::math::vec3f_t normal;
    };

    motor::graphics::vertex_buffer_t vertices;
    vertices.add_layout_element( motor::graphics::vertex_attribute::position,
        motor::graphics::type::tfloat, motor::graphics::type_struct::vec3 );
    vertices.add_layout_element( motor::graphics::vertex_attribute::normal,
        motor::graphics::type::tfloat, motor::graphics::type_struct::vec3 );

    vertices.resize( mesh.get_num_vertices() )
        .update< vertex >( [ &mesh ]( vertex * const data, size_t const count )
    {
        for( size_t i = 0; i < count; ++i )
        {
            data[ i ].position = mesh.get_vertex_position_3d( i );
            data[ i ].normal = mesh.get_vertex_normal_3d( i );
        }
    } );

    motor::graphics::index_buffer_t indices;
    indices.set_layout_element( motor::graphics::type::tuint );
    indices.resize( mesh.indices.size() )
        .update< uint_t >( [ &mesh ]( uint_t * const data, size_t const count )
    {
        for( size_t i = 0; i < count; ++i )
        {
            data[ i ] = mesh.indices[ i ];
        }
    } );

    return motor::graphics::geometry_object_t( name, motor::graphics::primitive_type::triangles,
        std::move( vertices ), std::move( indices ) );
}

inline motor::graphics::geometry_object_t make_cube( void_t )
{
    motor::geometry::tri_mesh_t cube;
    motor::geometry::cube_t::make( &cube, {} );

    motor::geometry::flat_tri_mesh_t mesh;
    cube.flatten( mesh );
    return make_geometry( "cube", mesh );
}

inline motor::graphics::geometry_object_t make_tetra( void_t )
{
    motor::geometry::polygon_mesh_t tetra;
    motor::geometry::tetra_t::make( &tetra, {} );

    motor::geometry::flat_tri_mesh_t mesh;
    tetra.flatten( mesh );
    return make_geometry( "tetra", mesh );
}
} // namespace scene_geometry
