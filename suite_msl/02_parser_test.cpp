#include "msl_test.hpp"

#include <motor/msl/generators/essl3_generator.h>
#include <motor/msl/generators/glsl4_generator.h>
#include <motor/msl/generators/hlsl5_generator.h>
#include <motor/msl/parser.h>

namespace
{
using namespace motor::core::types;
namespace msl = motor::msl;

bool_t check_array( msl::generated_code_cref_t generated, msl::api_type const api )
{
    if( !msl_test::check_stages( generated, api, { msl::shader_type::vertex_shader } ) )
    {
        return false;
    }

    auto const code = msl_test::compact( generated.shaders.front().codes.front().shader );
    auto const expected = api == msl::api_type::d3d11
                              ? "float2offset[2]={float2(-0.5,0.0),float2(0.5,0.0)}"
                              : "vec2offset[2]=vec2[2](vec2(-0.5,0.0),vec2(0.5,0.0))";

    if( code.find( expected ) == motor::string_t::npos )
    {
        std::fprintf( stderr, "Expected array initializer %s in:\n%s\n", expected, code.c_str() );
        return false;
    }

    return true;
}

bool_t run( void_t )
{
    motor::string_t source = R"(
        config offsets
        {
            vertex_shader
            {
                out vec4_t pos : position ;

                void main()
                {
                    vec2_t offset = { vec2_t( -0.5, 0.0 ), vec2_t( 0.5, 0.0 ) } ;
                    out.pos = vec4_t( offset[0] + offset[1], 0.0, 1.0 ) ;
                }
            }
        }
    )";

    msl::database_t database;
    msl::symbols_t symbols;
    database.insert( msl::parser_t( "offsets" ).process( std::move( source ) ), symbols );

    msl::generatable_t resolved;
    if( !msl_test::resolve( database, symbols, "offsets", resolved ) )
    {
        return false;
    }

    msl::generator_t generator( std::move( resolved ) );
    auto const glsl = generator.generate< msl::glsl::glsl4_generator_t >();
    auto const hlsl = generator.generate< msl::hlsl::hlsl5_generator_t >();
    auto const essl = generator.generate< msl::essl::essl3_generator_t >();

    return check_array( glsl, msl::api_type::gl4 ) && check_array( hlsl, msl::api_type::d3d11 ) &&
           check_array( essl, msl::api_type::es3 );
}
} // namespace

int_t main( void_t )
{
    return msl_test::finish( run() );
}
