#include "io_test.hpp"

using namespace motor::core::types;

namespace
{
bool_t test_load( motor::io::path_cref_t root )
{
    namespace io = motor::io;

    auto missing = io::global_t::load( root / "missing.txt" );
    bool_t rejected = false;

    auto const result = missing.wait_for_operation(
        [ & ]( char_cptr_t const data, size_t const size, io::result const status )
    { rejected = status == io::result::file_does_not_exist && !data && size == 0; } );

    if( result != io::result::file_does_not_exist || !rejected )
    {
        return io_test::fail( "Expected a missing file error with no data." );
    }

    auto const path = io::path_t( DATAPATH ) / "some_info.txt";

    if( !io_test::expect_data( io::global_t::load( path ), "file content hello world" ) )
    {
        return io_test::fail( "Unexpected contents of some_info.txt." );
    }

    return true;
}
} // namespace

int_t main( void_t )
{
    return io_test::run( test_load );
}
