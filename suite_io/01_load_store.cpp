#include "io_test.hpp"

using namespace motor::core::types;

namespace
{
bool_t test_load_store( motor::io::path_cref_t root )
{
    using namespace std::string_view_literals;

    auto const path = root / "round_trip.bin";
    auto constexpr bytes = "Motor\0I/O\r\n"sv;

    auto write = motor::io::global_t::store( path, bytes.data(), bytes.size() );

    if( !io_test::stored( write ) )
    {
        return io_test::fail( "Could not store the binary test data." );
    }

    if( !io_test::expect_data( motor::io::global_t::load( path ), bytes ) )
    {
        return io_test::fail( "The binary round trip changed the data or its length." );
    }

    return true;
}
} // namespace

int_t main( void_t )
{
    return io_test::run( test_load_store );
}
