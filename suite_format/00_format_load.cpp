#include "format_test.hpp"

using namespace motor::core::types;

namespace
{
bool_t load_checker( motor::format::module_registry_ref_t modules, motor::io::database_ref_t db )
{
    motor::io::location_t const location( "images.checker.png" );
    auto * item = modules.import_from( location, &db ).get();

    auto const * image = dynamic_cast< motor::format::image_item_cptr_t >( item );
    bool_t ok = false;

    if( image && image->img && image->img->get_image_ptr() )
    {
        auto const dims = image->img->get_dims();
        ok = dims.x() == 5 && dims.y() == 10 && dims.z() == 1;
    }

    motor::format::release( motor::move( item ) );

    if( !ok )
    {
        std::fprintf( stderr, "Expected checker.png to contain a 5 x 10 image.\n" );
    }

    return ok;
}
} // namespace

int_t main( void_t )
{
    return format_test::run( load_checker );
}
