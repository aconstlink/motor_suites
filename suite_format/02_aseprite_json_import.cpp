#include "format_test.hpp"

#include <motor/format/aseprite/aseprite_module.h>

using namespace motor::core::types;

namespace
{
bool_t import_aseprite( motor::format::module_registry_ref_t modules, motor::io::database_ref_t db )
{
    motor::io::location_t const location( "aseprite.a_stick_figure.json" );
    auto * item = modules.import_from( location, "aseprite", &db ).get();

    // The importer does not expose frames or tags in its document yet.
    bool_t const ok = dynamic_cast< motor::format::aseprite_json_item_cptr_t >( item ) != nullptr;
    motor::format::release( motor::move( item ) );

    if( !ok )
    {
        std::fprintf( stderr, "Expected an Aseprite document for a_stick_figure.json.\n" );
    }

    return ok;
}
} // namespace

int_t main( void_t )
{
    return format_test::run( import_aseprite );
}
