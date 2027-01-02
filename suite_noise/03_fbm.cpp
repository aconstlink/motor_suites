#include "noise_test.hpp"

#include <motor/noise/method/fbm.hpp>

#include <cstdio>

namespace
{
using namespace motor::core::types;

// The constant term keeps a frequency change from cancelling the amplitude change.
struct sample_function
{
    using type_t = float_t;

    mutable uint_t calls = 0;

    float_t noise( float_t const x, float_t const y = 0.0f, float_t const z = 0.0f ) const noexcept
    {
        ++calls;
        return 1.0f + x + 2.0f * y + 4.0f * z;
    }
};

template < typename Point >
bool_t check_octaves( Point const & point, float_t const linear_part )
{
    using fbm_t = motor::noise::fbm< sample_function >;

    auto const first = 1.0f + linear_part;
    auto const doubled = 1.0f + 2.0f * linear_part;
    auto const quadrupled = 1.0f + 4.0f * linear_part;

    // H = 1 and lacunarity = 2 halve the weight of each successive octave.
    auto const check = [ & ]( float_t const octaves, uint_t const calls, float_t const expected )
    {
        sample_function const sample;
        auto const sum = fbm_t::noise( point, 1.0f, 2.0f, octaves, sample );

        if( sample.calls != calls )
        {
            std::fprintf( stderr, "For %.1f octaves expected %u samples, got %u.\n", octaves, calls,
                sample.calls );
            return false;
        }

        return noise_test::near( sum, expected );
    };

    if( !check( 0.0f, 0, 0.0f ) || !check( 1.0f, 1, first ) ||
        !check( 1.5f, 2, first + 0.25f * doubled ) || !check( 2.0f, 2, first + 0.5f * doubled ) ||
        !check( 2.5f, 3, first + 0.5f * doubled + 0.125f * quadrupled ) )
    {
        return false;
    }

    // Changing H and lacunarity independently separates weighting from frequency scaling.
    sample_function const sample;
    auto const weighted = fbm_t::noise( point, 2.0f, 2.0f, 2.0f, sample );
    auto const scaled = fbm_t::noise( point, 1.0f, 4.0f, 2.0f, sample );

    return noise_test::near( weighted, first + 0.25f * doubled ) &&
           noise_test::near( scaled, first + 0.25f * quadrupled );
}

template < typename Point >
bool_t check_shifted_octaves( Point const & point )
{
    using fbm_t = motor::noise::fbm< sample_function >;
    sample_function const whole;
    sample_function const partial;

    fbm_t::noise2( point, 1.0f, 2.0f, 0.25f, 0.5f, 2.0f, whole );
    fbm_t::noise2( point, 1.0f, 2.0f, 0.25f, 0.5f, 2.5f, partial );

    return whole.calls == 2 && partial.calls == 3;
}
} // namespace

int_t main( void_t )
{
    if( !check_octaves( 0.125f, 0.125f ) )
    {
        return noise_test::fail( "Unexpected 1D fBm octave sum." );
    }

    motor::math::vec2f_t const xy( 0.125f, -0.25f );
    if( !check_octaves( xy, -0.375f ) )
    {
        return noise_test::fail( "Unexpected 2D fBm octave sum." );
    }

    motor::math::vec3f_t const xyz( 0.125f, -0.25f, 0.5f );
    if( !check_octaves( xyz, 1.625f ) )
    {
        return noise_test::fail( "Unexpected 3D fBm octave sum." );
    }

    if( !check_shifted_octaves( xy ) || !check_shifted_octaves( xyz ) )
    {
        return noise_test::fail( "Shifted fBm must sample only the requested octaves." );
    }

    return 0;
}
