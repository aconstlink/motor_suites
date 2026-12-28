#pragma once

#include <motor/format/global.h>
#include <motor/io/database.h>
#include <motor/log/global.h>
#include <motor/memory/global.h>

#include <cstdio>
#include <exception>

namespace format_test
{
using namespace motor::core::types;

using test_t = bool_t ( * )( motor::format::module_registry_ref_t, motor::io::database_ref_t );

inline int_t run( test_t const test )
{
    auto const initial = motor::memory::global::get_sib();
    auto * modules = motor::format::global::register_default_modules(
        motor::shared( motor::format::module_registry_t() ) );

    bool_t ok = false;

    try
    {
        motor::io::database_t db( DATAPATH, "working", "data" );
        ok = test( *modules, db );
    } catch( std::exception const & error )
    {
        std::fprintf( stderr, "Format test failed: %s\n", error.what() );
    }

    motor::release( motor::move( modules ) );
    motor::io::global::deinit();
    motor::log::global::deinit();

    if( motor::memory::global::get_sib() != initial )
    {
        motor::memory::global::dump_to_std();
        return 2;
    }

    return ok ? 0 : 1;
}
} // namespace format_test
