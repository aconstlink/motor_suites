#include "msl_test.hpp"

#include <motor/io/database.h>
#include <motor/io/global.h>
#include <motor/msl/generators/glsl4_generator.h>
#include <motor/msl/generators/hlsl5_generator.h>
#include <motor/msl/parser.h>

namespace
{
using namespace motor::core::types;
namespace io = motor::io;
namespace msl = motor::msl;

bool_t check_shader( msl::generated_code_cref_t generated, msl::api_type const api )
{
    using stage = msl::shader_type;

    if( !msl_test::check_stages( generated, api, { stage::vertex_shader, stage::pixel_shader } ) )
    {
        return false;
    }

    for( auto const & shader : generated.shaders )
    {
        if( shader.type != stage::vertex_shader ) continue;

        auto const code = msl_test::compact( shader.codes.front().shader );

        // Check the calls, since a function prototype alone does not exercise the chain.
        if( code.find( "=msl_lib_b_clip_position(" ) == motor::string_t::npos ||
            code.find( "(msl_lib_a_shift(" ) == motor::string_t::npos )
        {
            return msl_test::fail(
                "Expected the vertex shader to call lib_b and lib_b to call lib_a." );
        }
    }

    return true;
}

bool_t run( void_t )
{
    io::database_t files( DATAPATH, "working", "data" );
    msl::database_t database;
    msl::symbols_t symbols;

    for( char_cptr_t const name : { "lib_a.msl", "lib_b.msl", "effect.msl" } )
    {
        motor::string_t source;
        auto access = files.load( io::location_t( name ) );
        bool_t const loaded = access.wait_for_operation(
            [ & ]( char_cptr_t const data, size_t const size, io::result const status )
        {
            if( data && ( status == io::result::ok || status == io::result::cached_data ) )
            {
                source.assign( data, size );
            }
        } );

        if( !loaded || source.empty() )
        {
            std::fprintf( stderr, "Could not read %s.\n", name );
            return false;
        }

        database.insert( msl::parser_t( name ).process( std::move( source ) ), symbols );
    }

    msl::generatable_t resolved;
    if( !msl_test::resolve( database, symbols, "myconfig", resolved ) )
    {
        return false;
    }

    if( resolved.frags.size() != 2 )
    {
        return msl_test::fail( "Expected the two library functions from lib_a and lib_b." );
    }

    msl::generator_t generator( std::move( resolved ) );
    auto const glsl = generator.generate< msl::glsl::glsl4_generator_t >();
    auto const hlsl = generator.generate< msl::hlsl::hlsl5_generator_t >();

    return check_shader( glsl, msl::api_type::gl4 ) && check_shader( hlsl, msl::api_type::d3d11 );
}
} // namespace

int_t main( void_t )
{
    bool_t const passed = run();
    motor::io::global_t::deinit();

    return msl_test::finish( passed );
}
