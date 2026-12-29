#pragma once

#include <motor/io/database.h>

#include <cstdio>

namespace shader_source
{
using namespace motor::core::types;

inline motor::string_t read(
    motor::io::database_ref_t db, motor::io::location_cref_t location, bool_t const reload = false )
{
    motor::string_t source;

    bool_t const loaded = db.load( location, reload )
                              .wait_for_operation( [ &source ]( char_cptr_t const data,
                                                       size_t const size, motor::io::result const )
    {
        if( data && size > 0 )
        {
            source.assign( data, size );
        }
    } );

    if( !loaded || source.empty() )
    {
        std::fprintf( stderr, "Could not load %s.\n", location.as_string().c_str() );
        return {};
    }

    return source;
}
} // namespace shader_source
