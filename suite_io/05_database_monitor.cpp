#include "io_test.hpp"

#include <motor/io/database.h>
#include <motor/memory/global.h>
#include <motor/std/filesystem>

#include <chrono>
#include <thread>

using namespace motor::core::types;

namespace
{
namespace io = motor::io;
using notify = io::monitor_t::notify;

bool_t wait_for_event(
    io::monitor_ref_t monitor, io::location_cref_t location, notify const expected )
{
    using namespace std::chrono_literals;
    auto const deadline = std::chrono::steady_clock::now() + 4s;

    while( std::chrono::steady_clock::now() < deadline )
    {
        size_t events = 0;
        bool_t matches = false;

        monitor.for_each_and_swap( [ & ]( io::location_cref_t loc, notify const event )
        {
            ++events;
            matches = loc == location && event == expected;
        } );

        if( events != 0 )
        {
            return events == 1 && matches;
        }

        std::this_thread::sleep_for( 10ms );
    }

    return false;
}

bool_t test_database_monitor( io::path_cref_t root )
{
    io::location_t const location( "observed.txt" );
    auto const file = root / "working" / location.as_path();

    constexpr std::string_view original = "Before the change";
    auto create = io::global_t::store( file, original.data(), original.size() );

    if( !io_test::stored( create ) )
    {
        return io_test::fail( "Could not create observed.txt." );
    }

    io::location_t const remaining( "remaining.txt" );
    motor::filesystem::copy_file( file, root / "working" / remaining.as_path() );

    // Make the change visible even on filesystems with coarse timestamps.
    auto const earlier =
        motor::filesystem::file_time_type::clock::now() - std::chrono::minutes( 1 );
    motor::filesystem::last_write_time( file, earlier );

    auto global = motor::shared( io::monitor_t() );
    motor::mtr_release_guard< io::monitor_t > global_guard( global );

    auto local = motor::shared( io::monitor_t() );
    motor::mtr_release_guard< io::monitor_t > local_guard( local );

    io::database_t db( root, "working", "data" );
    db.attach( motor::share( global ) );

    // Keep an access to the second file across the removal of the first.
    auto access = db.load( remaining );
    if( !io_test::expect_data( access, original ) )
    {
        return io_test::fail( "Could not read remaining.txt." );
    }

    // A duplicate registration must be removed by a single detach.
    db.attach( location, motor::share( local ) );
    db.attach( location, motor::share( local ) );
    db.detach( location, local );

    constexpr std::string_view updated = "After the change";
    auto write = db.store( location, updated.data(), updated.size() );

    if( !io_test::stored( write ) )
    {
        return io_test::fail( "Could not update observed.txt." );
    }

    if( !wait_for_event( *global, location, notify::change ) )
    {
        return io_test::fail( "Expected a database change notification for observed.txt." );
    }

    // Reattach after the change was dispatched, before deleting the file.
    db.attach( location, motor::share( local ) );

    bool_t received_while_detached = false;
    local->for_each_and_swap(
        [ & ]( io::location_cref_t, notify const ) { received_while_detached = true; } );

    if( received_while_detached )
    {
        return io_test::fail( "The detached file monitor still received the change." );
    }

    if( !motor::filesystem::remove( file ) )
    {
        return io_test::fail( "Could not remove observed.txt." );
    }

    if( !wait_for_event( *global, location, notify::deletion ) ||
        !wait_for_event( *local, location, notify::deletion ) )
    {
        return io_test::fail( "Both monitors must report the deletion of observed.txt." );
    }

    motor::string_t extension;
    if( db.lookup_extension( location.as_string(), extension ) ||
        !io_test::expect_data( access.load( true ), original ) )
    {
        return io_test::fail( "Removing observed.txt left an incorrect database index." );
    }

    // A missing file must not retain the transferred reference.
    db.attach( location, motor::share( local ) );
    db.detach( location, local );
    db.detach( global );

    return true;
}
} // namespace

int_t main( void_t )
{
    return io_test::run( test_database_monitor );
}
