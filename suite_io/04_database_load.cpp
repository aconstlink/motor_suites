#include "io_test.hpp"

#include <motor/io/database.h>

#include <fstream>
#include <iterator>

using namespace motor::core::types;

namespace
{
namespace io = motor::io;

bool_t test_database_load( io::path_cref_t root )
{
    io::location_t const image( "images.checker.png" );
    io::path_t const image_path = io::path_t( "images" ) / "checker.png";

    if( image.sub_location( 2 ).as_string() != "images.checker" ||
        image.sub_location( -2 ).as_string() != "images" ||
        image.as_path().lexically_normal() != image_path ||
        io::location_t::from_path( image_path ) != image )
    {
        return io_test::fail( "Unexpected location or path for images/checker.png." );
    }

    io::path_t const source( DATAPATH );
    auto const working = root / "working";

    motor::filesystem::create_directory( working / "images" );
    motor::filesystem::copy_file( source / image_path, working / image_path );
    motor::filesystem::copy_file( source / "some_info.txt", working / "some_info.txt" );

    // Check indexing and teardown without any pending loads, then reopen the database.
    {
        io::database_t db( root, "working", "data" );
        motor::string_t extension;

        if( !db.lookup_extension( image.as_string(), extension ) || extension != ".png" )
        {
            return io_test::fail( "The database did not index images.checker.png." );
        }
    }

    io::database_t db( root, "working", "data" );

    if( !io_test::expect_data(
            db.load( io::location_t( "some_info.txt" ) ), "file content hello world" ) )
    {
        return io_test::fail( "Could not read the text file at the database root." );
    }

    std::ifstream input( source / image_path, std::ios::binary );
    motor::string_t const png{
        std::istreambuf_iterator< char_t >( input ), std::istreambuf_iterator< char_t >() };

    if( png.empty() || !io_test::expect_data( db.load( image ), png ) )
    {
        return io_test::fail( "The database image differs from the original PNG." );
    }

    // An unknown location has no file record and cannot start a read.
    bool_t called = false;
    auto missing = db.load( io::location_t( "missing.txt" ) );
    bool_t const loaded = missing.wait_for_operation(
        [ & ]( char_cptr_t const, size_t const, io::result const ) { called = true; } );

    if( loaded || called )
    {
        return io_test::fail( "An unknown location unexpectedly triggered a database load." );
    }

    return true;
}
} // namespace

int_t main( void_t )
{
    return io_test::run( test_database_load );
}
