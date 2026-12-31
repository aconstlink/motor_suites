#include "msl_test.hpp"

#include <motor/msl/generators/essl3_generator.h>
#include <motor/msl/generators/glsl4_generator.h>
#include <motor/msl/generators/hlsl5_generator.h>
#include <motor/msl/parser.h>

namespace
{
using namespace motor::core::types;
namespace msl = motor::msl;

bool_t check_noise(
    msl::generated_code_cref_t generated, msl::api_type const api, bool_t const perlin )
{
    using stage = msl::shader_type;

    if( !msl_test::check_stages( generated, api, { stage::vertex_shader, stage::pixel_shader } ) )
    {
        return false;
    }

    bool_t const hlsl = api == msl::api_type::d3d11;
    motor::string_t const noise_call = hlsl ? "__bi_noise_1__(" : "_msl_bi_noise_1_msl_(";
    motor::string_t const perlin_call = hlsl ? "__bi_perlin_1_2__(" : "_msl_bi_perlin_1_2_msl_(";

    for( auto const & shader : generated.shaders )
    {
        auto const code = msl_test::compact( shader.codes.front().shader );

        // Each stage contains helper definitions. Check the calls in the actual shader code.
        if( code.find( "return" + noise_call + "y)" ) == motor::string_t::npos )
        {
            return msl_test::fail( "The scalar noise call in the helper was not expanded." );
        }

        motor::string_t expected;
        if( shader.type == stage::vertex_shader )
        {
            expected = noise_call + "1.0)";
        }
        else if( perlin )
        {
            expected = perlin_call + ( hlsl ? "float2" : "vec2" ) + "(1.0,2.0),50)";
        }
        else
        {
            expected = noise_call + ( hlsl ? "float3" : "vec3" ) + "(1.0,2.0,4.0))";
        }

        if( code.find( "=" + expected ) == motor::string_t::npos )
        {
            std::fprintf( stderr, "Missing noise assignment using %s.\n", expected.c_str() );
            return false;
        }
    }

    return true;
}

bool_t run_case( bool_t const perlin )
{
    auto const expression =
        perlin ? "perlin_1d( vec2_t( 1.0, 2.0 ) )" : "noise_1d( vec3_t( 1.0, 2.0, 4.0 ) )";

    motor::string_t source = R"(
        config noise_test
        {
            vertex_shader
            {
                in vec4_t pos : position ;
                out vec4_t pos : position ;

                float_t sample_noise( float_t y )
                {
                    return noise_1d( y ) ;
                }

                void main()
                {
                    out.pos = in.pos ;
                    out.pos.x = noise_1d( 1.0 ) ;
                    out.pos.y = sample_noise( in.pos.y ) ;
                }
            }

            pixel_shader
            {
                out vec4_t color : color ;

                float_t sample_noise( float_t y )
                {
                    return noise_1d( y ) ;
                }

                void main()
                {
                    float_t value = )";
    source += expression;
    source += R"( ;
                    out.color = vec4_t( value, sample_noise( 0.5 ), value, 1.0 ) ;
                }
            }
        }
    )";

    msl::database_t database;
    msl::symbols_t symbols;
    database.insert( msl::parser_t( "noise_test" ).process( std::move( source ) ), symbols );

    msl::generatable_t resolved;
    if( !msl_test::resolve( database, symbols, "noise_test", resolved ) )
    {
        return false;
    }

    msl::generator_t generator( std::move( resolved ) );
    auto const glsl = generator.generate< msl::glsl::glsl4_generator_t >();
    auto const hlsl = generator.generate< msl::hlsl::hlsl5_generator_t >();
    auto const essl = generator.generate< msl::essl::essl3_generator_t >();

    return check_noise( glsl, msl::api_type::gl4, perlin ) &&
           check_noise( hlsl, msl::api_type::d3d11, perlin ) &&
           check_noise( essl, msl::api_type::es3, perlin );
}
} // namespace

int_t main( void_t )
{
    bool_t const noise = run_case( false );
    bool_t const perlin = run_case( true );

    return msl_test::finish( noise && perlin );
}
