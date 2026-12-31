#pragma once

#include <motor/log/global.h>
#include <motor/memory/global.h>
#include <motor/msl/dependency_resolver.hpp>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <initializer_list>

namespace msl_test
{
using namespace motor::core::types;
namespace msl = motor::msl;

inline bool_t fail( char_cptr_t const message )
{
    std::fprintf( stderr, "%s\n", message );
    return false;
}

inline bool_t resolve( msl::database_ref_t database, msl::symbols_cref_t symbols,
    char_cptr_t const name, msl::generatable_ref_t result )
{
    if( symbols.size() != 1 || symbols.front().expand() != name )
    {
        std::fprintf( stderr, "Expected exactly one MSL configuration named %s.\n", name );
        return false;
    }

    result = msl::dependency_resolver_t().resolve( &database, symbols.front() );

    for( auto const & missing : result.missing )
    {
        std::fprintf( stderr, "%s: missing symbol %s\n", name, missing.expand().c_str() );
    }

    return result.missing.empty();
}

inline bool_t check_stages( msl::generated_code_cref_t generated, msl::api_type const api,
    std::initializer_list< msl::shader_type > const expected )
{
    if( generated.shaders.size() != expected.size() )
    {
        return fail( "Unexpected number of generated shader stages." );
    }

    for( auto const type : expected )
    {
        auto const count = std::count_if( generated.shaders.begin(), generated.shaders.end(),
            [ type ]( auto const & stage ) { return stage.type == type; } );

        if( count != 1 )
        {
            return fail( "Missing or duplicate shader stage." );
        }
    }

    for( auto const & stage : generated.shaders )
    {
        if( stage.codes.size() != 1 )
        {
            return fail( "Expected one source per shader stage." );
        }

        auto const & code = stage.codes.front();

        if( code.api != api || code.shader.empty() ||
            code.shader.find( "INVALID_ARGS" ) != motor::string_t::npos )
        {
            return fail( "Invalid shader source or unexpected target API." );
        }
    }

    return true;
}

inline motor::string_t compact( motor::string_cref_t code )
{
    motor::string_t result;
    result.reserve( code.size() );

    for( char_t const c : code )
    {
        if( !std::isspace( static_cast< byte_t >( c ) ) )
        {
            result += c;
        }
    }

    return result;
}

inline int_t finish( bool_t const passed )
{
    motor::log::global_t::deinit();
    auto const remaining = motor::memory::global_t::dump_to_std();

    return passed && remaining == 0 ? 0 : 1;
}
} // namespace msl_test
