#include "format_test.hpp"

using namespace motor::core::types;

namespace
{
bool_t check_giraffe( motor::format::mesh_item_cref_t mesh )
{
    if( mesh.geos.size() != 1 )
    {
        std::fprintf( stderr, "Expected a single group in giraffe.obj.\n" );
        return false;
    }

    auto const & geometry = mesh.geos.front();
    auto const & polygons = geometry.poly.polygons;

    if( geometry.name.find( "zurafa_biblo" ) == motor::string_t::npos || polygons.size() != 548 ||
        geometry.poly.indices.size() != 548 * 4 )
    {
        std::fprintf( stderr, "Expected 548 quads in the zurafa_biblo group.\n" );
        return false;
    }

    for( size_t i = 0; i < polygons.size(); ++i )
    {
        if( polygons[ i ] != 4 )
        {
            std::fprintf( stderr, "Polygon %zu is not a quad.\n", i );
            return false;
        }
    }

    if( geometry.material_idx >= mesh.materials.size() ||
        mesh.materials[ geometry.material_idx ].original_name != "wire_177088026" )
    {
        std::fprintf( stderr, "Expected the material from giraffe_obj.mtl.\n" );
        return false;
    }

    return true;
}

bool_t import_obj( motor::format::module_registry_ref_t modules, motor::io::database_ref_t db )
{
    motor::io::location_t const location( "meshes.giraffe.obj" );
    auto * item = modules.import_from( location, "wavefront", &db ).get();

    auto const * mesh = dynamic_cast< motor::format::mesh_item_cptr_t >( item );
    if( !mesh )
    {
        std::fprintf( stderr, "Could not import giraffe.obj as a mesh.\n" );
    }

    bool_t const ok = mesh && check_giraffe( *mesh );
    motor::format::release( motor::move( item ) );

    return ok;
}
} // namespace

int_t main( void_t )
{
    return format_test::run( import_obj );
}
