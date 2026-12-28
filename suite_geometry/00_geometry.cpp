#include <motor/geometry/3d/cube.h>
#include <motor/geometry/mesh/flat_tri_mesh.h>
#include <motor/geometry/mesh/tri_mesh.h>
#include <motor/memory/global.h>

#include <algorithm>
#include <cstdio>

using namespace motor::core::types;

namespace
{
namespace geometry = motor::geometry;

bool_t valid_indices( geometry::uints_cref_t indices, size_t const count )
{
    return indices.size() == 12 * 3 &&
           std::all_of( indices.data(), indices.data() + indices.size(),
               [ count ]( uint_t const index ) { return index < count; } );
}

bool_t valid_cube( geometry::tri_mesh_cref_t cube )
{
    if( cube.positions.size() != 8 * 3 || !valid_indices( cube.indices, 8 ) )
    {
        return false;
    }

    if( cube.normals.size() != 1 || cube.normals_indices.size() != 1 ||
        cube.normals[ 0 ].size() != 6 * 3 || !valid_indices( cube.normals_indices[ 0 ], 6 ) )
    {
        return false;
    }

    if( cube.texcoords.size() != 2 || cube.texcoords_indices.size() != 2 )
    {
        return false;
    }

    for( size_t layer = 0; layer < cube.texcoords.size(); ++layer )
    {
        if( cube.texcoords[ layer ].size() != 4 * 2 ||
            !valid_indices( cube.texcoords_indices[ layer ], 4 ) )
        {
            return false;
        }
    }

    return true;
}

bool_t check_flat_mesh( geometry::tri_mesh_cref_t cube, geometry::flat_tri_mesh_cref_t flat )
{
    // Each face needs four distinct vertices after the attribute indices are combined.
    size_t const vertices = 6 * 4;

    if( !valid_indices( flat.indices, vertices ) || flat.get_num_vertices() != vertices ||
        flat.get_num_normals() != vertices || flat.texcoords.size() != 2 ||
        flat.get_num_texcoords( 0 ) != vertices || flat.get_num_texcoords( 1 ) != vertices )
    {
        std::fprintf( stderr, "Expected 24 vertices with normals and two UV sets.\n" );
        return false;
    }

    // The source mesh has separate indices for each attribute. The flat mesh shares one.
    for( size_t i = 0; i < flat.indices.size(); ++i )
    {
        size_t const vertex = flat.indices[ i ];
        auto const position = flat.get_vertex_position_3d( vertex );
        auto const normal = flat.get_vertex_normal_3d( vertex );

        size_t const position_offset = 3 * cube.indices[ i ];
        size_t const normal_offset = 3 * cube.normals_indices[ 0 ][ i ];

        for( size_t component = 0; component < 3; ++component )
        {
            if( position[ component ] != cube.positions[ position_offset + component ] ||
                normal[ component ] != cube.normals[ 0 ][ normal_offset + component ] )
            {
                std::fprintf( stderr, "Unexpected position or normal at vertex %zu.\n", vertex );
                return false;
            }
        }

        for( size_t layer = 0; layer < cube.texcoords.size(); ++layer )
        {
            auto const uv = flat.get_vertex_texcoord( layer, vertex );
            auto const & source = cube.texcoords[ layer ];
            size_t const offset = 2 * cube.texcoords_indices[ layer ][ i ];

            if( uv.x() != source[ offset ] || uv.y() != source[ offset + 1 ] )
            {
                std::fprintf( stderr, "Unexpected UV set %zu at vertex %zu.\n", layer, vertex );
                return false;
            }
        }
    }

    // The first missing vertex and UV layer must return zero vectors.
    if( flat.get_vertex_normal_3d( vertices ).length2() != 0.0f ||
        flat.get_vertex_texcoord( 0, vertices ).length2() != 0.0f ||
        flat.get_vertex_texcoord( flat.texcoords.size(), 0 ).length2() != 0.0f )
    {
        std::fprintf( stderr, "Expected zero vectors for out-of-range attribute indices.\n" );
        return false;
    }

    return true;
}

bool_t test_cube( void_t )
{
    geometry::tri_mesh_t cube;

    if( !geometry::success( geometry::cube_t::make( &cube, {} ) ) || !valid_cube( cube ) )
    {
        std::fprintf(
            stderr, "Expected a cube with twelve triangles and valid attribute indices.\n" );
        return false;
    }

    geometry::flat_tri_mesh_t flat;

    if( !geometry::success( cube.flatten( flat ) ) )
    {
        std::fprintf( stderr, "Could not flatten the cube.\n" );
        return false;
    }

    return check_flat_mesh( cube, flat );
}
} // namespace

int_t main( void_t )
{
    auto const initial = motor::memory::global::get_sib();
    bool_t const ok = test_cube();

    if( motor::memory::global::get_sib() != initial )
    {
        motor::memory::global::dump_to_std();
        return 2;
    }

    return ok ? 0 : 1;
}
