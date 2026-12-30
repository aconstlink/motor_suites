#include "io_test.hpp"

#include <future>

using namespace motor::core::types;

namespace
{
bool_t test_async( motor::io::path_cref_t root )
{
    namespace io = motor::io;

    auto const source = io::path_t( DATAPATH ) / "some_info.txt";
    auto const destination = root / "async.txt";
    std::string_view constexpr text = "Written asynchronously";

    auto read = io::global_t::load( source, std::launch::async );
    auto write = io::global_t::store( destination, text.data(), text.size(), std::launch::async );

    // Complete both operations even if the first one fails.
    bool_t const ready = read.can_wait() && write.can_wait();
    bool_t const loaded = io_test::expect_data( read, "file content hello world" );
    bool_t const stored = io_test::stored( write );

    if( !ready || read.can_wait() || write.can_wait() )
    {
        return io_test::fail( "Each asynchronous handle must be waitable exactly once." );
    }

    if( !loaded || !stored )
    {
        return io_test::fail( "The asynchronous read or write failed." );
    }

    auto verify = io::global_t::load( destination, std::launch::deferred );

    if( !verify.can_wait() || !io_test::expect_data( verify, text ) || verify.can_wait() )
    {
        return io_test::fail( "The deferred read did not return the stored data exactly once." );
    }

    return true;
}
} // namespace

int_t main( void_t )
{
    return io_test::run( test_async );
}
