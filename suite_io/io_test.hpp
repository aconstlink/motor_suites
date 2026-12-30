#pragma once

#include <motor/io/global.h>
#include <motor/log/global.h>
#include <motor/memory/global.h>

#include <chrono>
#include <cstdio>
#include <exception>
#include <string>
#include <string_view>
#include <system_error>

namespace io_test
{
using namespace motor::core::types;
namespace io = motor::io;

inline bool_t fail( char_cptr_t const message )
{
    std::fprintf( stderr, "%s\n", message );
    return false;
}

inline bool_t stored( io::system_t::store_handle_t & operation )
{
    auto status = io::result::invalid;
    auto const result =
        operation.wait_for_operation( [ & ]( io::result const value ) { status = value; } );

    return result == io::result::ok && status == io::result::ok;
}

// A database access reports success as a bool. A file handle returns an I/O result.
inline bool_t completed( bool_t const result )
{
    return result;
}

inline bool_t completed( io::result const result )
{
    return result == io::result::ok;
}

inline bool_t expect_data( auto && operation, std::string_view const expected )
{
    bool_t matches = false;
    auto const result = operation.wait_for_operation(
        [ & ]( char_cptr_t const data, size_t const size, io::result const status )
    {
        // Motor releases the read buffer after this callback.
        matches = status == io::result::ok && data && std::string_view( data, size ) == expected;
    } );

    return completed( result ) && matches;
}

using test_t = bool_t ( * )( io::path_cref_t );

inline int_t run( test_t const test )
{
    auto const initial = motor::memory::global_t::get_sib();
    auto const id = std::chrono::steady_clock::now().time_since_epoch().count();
    io::path_t const root = io::path_t( IO_TEST_ROOT ) / std::to_string( id );

    bool_t created = false;
    bool_t ok = false;

    try
    {
        // Only remove a directory created by this invocation.
        created = motor::filesystem::create_directories( root );
        if( created )
        {
            motor::filesystem::create_directory( root / "working" );
            ok = test( root );
        }
        else
        {
            fail( "The I/O test directory already exists." );
        }
    } catch( std::exception const & error )
    {
        fail( error.what() );
    }

    io::global_t::deinit();
    motor::log::global_t::deinit();

    if( created )
    {
        std::error_code error;
        motor::filesystem::remove_all( root, error );
        if( error )
        {
            ok = fail( "Could not remove the I/O test directory." );
        }
    }

    if( motor::memory::global_t::get_sib() != initial )
    {
        motor::memory::global_t::dump_to_std();
        return 2;
    }

    return ok ? 0 : 1;
}
} // namespace io_test
