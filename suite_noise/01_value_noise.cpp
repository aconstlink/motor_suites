#include "noise_test.hpp"

#include <motor/noise/method/value_noise.h>

#include <cmath>

namespace
{
using namespace motor::core::types;

bool_t in_range( float_t const value )
{
    return std::isfinite( value ) && value >= -1.0f && value <= 1.0f;
}
} // namespace

int_t main( void_t )
{
    motor::noise::value_noise_t const zero;
    if( zero.noise( 0.25f ) != 0.0f || zero.noise( 1.5f, 2.5f ) != 0.0f ||
        zero.noise( 1.5f, 2.5f, 3.5f ) != 0.0f )
    {
        return noise_test::fail( "Default value noise must be zero in every dimension." );
    }

    motor::noise::value_noise_t const noise( 127436, 8, 3 );

    // At a quarter of a cell the cubic smooth step gives the right endpoint weight 5/32.
    auto const left = noise.lattice( 3 );
    auto const right = noise.lattice( 4 );
    auto const quarter = noise.noise( 3.25f );

    if( noise_test::near( left, right ) || !noise_test::near( noise.noise( 3.0f ), left ) ||
        !noise_test::near( noise.noise( 4.0f ), right ) ||
        !noise_test::near( quarter, left + ( right - left ) * ( 5.0f / 32.0f ) ) )
    {
        return noise_test::fail(
            "1D value noise must smoothly interpolate adjacent lattice values." );
    }

    auto const center = noise.noise( 3.5f, 7.5f );
    auto const bottom = noise.lattice( 3, 7 ) + noise.lattice( 4, 7 );
    auto const top = noise.lattice( 3, 8 ) + noise.lattice( 4, 8 );
    auto const average = 0.25f * ( bottom + top );

    if( !noise_test::near( noise.noise( 3.0f, 7.0f ), noise.lattice( 3, 7 ) ) ||
        !noise_test::near( center, average ) )
    {
        return noise_test::fail(
            "2D value noise must match the corner and average the cell center." );
    }

    // At (1/4, 1/2, 3/4) the smooth step weights are 5/32, 1/2 and 27/32.
    auto const slice = [ & ]( uint_t const z )
    {
        auto const a = 0.5f * ( noise.lattice( 3, 7, z ) + noise.lattice( 3, 8, z ) );
        auto const b = 0.5f * ( noise.lattice( 4, 7, z ) + noise.lattice( 4, 8, z ) );
        return std::lerp( a, b, 5.0f / 32.0f );
    };

    motor::math::vec3f_t const point( 3.25f, 7.5f, 11.75f );
    auto const expected = std::lerp( slice( 11 ), slice( 12 ), 27.0f / 32.0f );
    auto const value = noise.noise( point.x(), point.y(), point.z() );

    if( !noise_test::near( noise.noise( 3.0f, 7.0f, 11.0f ), noise.lattice( 3, 7, 11 ) ) ||
        !noise_test::near( value, expected ) ||
        !noise_test::near( noise.noise( point ), expected ) )
    {
        return noise_test::fail( "3D value noise must smoothly interpolate all eight corners." );
    }

    if( !in_range( left ) || !in_range( right ) || !in_range( quarter ) || !in_range( center ) ||
        !in_range( value ) )
    {
        return noise_test::fail( "Interpolated values must be finite and in [-1, 1]." );
    }

    auto const period = float_t( noise.get_num_entries() );
    if( !noise_test::near( noise.noise( -0.25f ), noise.noise( period - 0.25f ) ) ||
        !noise_test::near(
            noise.noise( -1.25f, -2.5f ), noise.noise( period - 1.25f, period - 2.5f ) ) ||
        !noise_test::near( noise.noise( point.x(), point.y(), point.z() - period ), expected ) )
    {
        return noise_test::fail(
            "Negative positions must wrap to the corresponding positive cell." );
    }

    // Both positions lie outside the signed 32-bit range and span whole table periods.
    constexpr float_t distant = 4294967296.0f;
    if( !noise_test::near( noise.noise( distant ), noise.lattice( 0 ) ) ||
        !noise_test::near( noise.noise( -distant ), noise.lattice( 0 ) ) )
    {
        return noise_test::fail( "Large lattice coordinates must retain the table period." );
    }

    return 0;
}
