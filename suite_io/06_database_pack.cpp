#include "io_test.hpp"

#include <motor/io/database.h>

using namespace motor::core::types;

namespace
{
namespace io = motor::io;

bool_t test_database_pack( io::path_cref_t root )
{
    io::location_t const title( "title.txt" );
    io::location_t const level( "levels.first.txt" );

    constexpr std::string_view packed_title = "Original";
    constexpr std::string_view packed_level = "First level in the archive";
    constexpr std::string_view local_title = "Local title";

    // The database indexes the source files and their sizes at construction.
    auto const source = root / "source";
    auto write_title =
        io::global_t::store( source / "title.txt", packed_title.data(), packed_title.size() );
    if( !io_test::stored( write_title ) )
    {
        return io_test::fail( "Could not write the source title." );
    }

    auto write_level = io::global_t::store(
        source / "levels" / "first.txt", packed_level.data(), packed_level.size() );
    if( !io_test::stored( write_level ) )
    {
        return io_test::fail( "Could not write the source level." );
    }

    {
        io::database_t db( root, "source", "data" );
        if( !db.pack() )
        {
            return io_test::fail( "Could not pack the source files." );
        }
    }

    // The empty working directory forces both reads to come from data.mdb.
    {
        io::database_t db( root, "working", "data" );
        if( !io_test::expect_data( db.load( title ), packed_title ) ||
            !io_test::expect_data( db.load( level ), packed_level ) )
        {
            return io_test::fail( "The packed files do not match their source data." );
        }

        auto write_local = db.store( title, local_title.data(), local_title.size() );
        if( !io_test::stored( write_local ) )
        {
            return io_test::fail( "Could not write the local title." );
        }
    }

    // On reopening, only the title should come from the working directory.
    io::database_t db( root, "working", "data" );
    if( !io_test::expect_data( db.load( title ), local_title ) )
    {
        return io_test::fail( "The local title did not override the packed title." );
    }

    if( !io_test::expect_data( db.load( level ), packed_level ) )
    {
        return io_test::fail( "The level should still be loaded from the archive." );
    }

    return true;
}
} // namespace

int_t main( void_t )
{
    return io_test::run( test_database_pack );
}
