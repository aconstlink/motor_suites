#include "noise_test.hpp"

#include <motor/noise/method/gradient_noise.h>

namespace
{
using namespace motor::core::types;

// A line through lattice points must cross zero continuously and vary between the points.
template < typename Sample >
bool_t check_axis( Sample const & sample )
{
    constexpr float_t step = 1.0f / 4096.0f;
    bool_t varies = false;

    for( uint_t i = 1; i <= 8; ++i )
    {
        auto const point = float_t( i );
        if( !noise_test::near( sample( point ), 0.0f ) ||
            !noise_test::near( sample( point - step ), 0.0f, 2.0f * step ) ||
            !noise_test::near( sample( point + step ), 0.0f, 2.0f * step ) )
        {
            return false;
        }

        auto const inside = sample( point + 0.25f );
        if( !std::isfinite( inside ) ) return false;
        if( !noise_test::near( inside, 0.0f ) ) varies = true;
    }

    return varies;
}
} // namespace

int_t main( void_t )
{
    motor::noise::gradient_noise_t const noise( 127436, 8, 3 );

    if( !check_axis( [ & ]( float_t const x ) { return noise.noise( x ); } ) )
    {
        return noise_test::fail( "1D gradient noise must vary and meet zero at lattice points." );
    }

    if( !check_axis( [ & ]( float_t const x ) { return noise.noise( x, 3.0f ); } ) ||
        !check_axis( [ & ]( float_t const y ) { return noise.noise( 2.0f, y ); } ) )
    {
        return noise_test::fail( "2D gradient noise must vary continuously along both axes." );
    }

    if( !check_axis( [ & ]( float_t const x ) { return noise.noise( x, 3.0f, 4.0f ); } ) ||
        !check_axis( [ & ]( float_t const y ) { return noise.noise( 2.0f, y, 4.0f ); } ) ||
        !check_axis( [ & ]( float_t const z ) { return noise.noise( 2.0f, 3.0f, z ); } ) )
    {
        return noise_test::fail( "3D gradient noise must vary continuously along all three axes." );
    }

    motor::math::vec2f_t const xy( 1.25f, 2.5f );
    motor::math::vec3f_t const xyz( 1.25f, 2.5f, 3.75f );

    if( !noise_test::near( noise.noise( xy ), noise.noise( xy.x(), xy.y() ) ) ||
        !noise_test::near( noise.noise( xyz ), noise.noise( xyz.x(), xyz.y(), xyz.z() ) ) )
    {
        return noise_test::fail(
            "Vector and scalar coordinates must yield the same gradient noise." );
    }

    auto const period = float_t( noise.get_num_entries() );
    if( !noise_test::near( noise.noise( -0.25f ), noise.noise( period - 0.25f ) ) ||
        !noise_test::near( noise.noise( 1.25f, -0.5f ), noise.noise( 1.25f, period - 0.5f ) ) ||
        !noise_test::near(
            noise.noise( 1.25f, 2.5f, -0.75f ), noise.noise( 1.25f, 2.5f, period - 0.75f ) ) )
    {
        return noise_test::fail(
            "Negative gradient noise coordinates must repeat after one period." );
    }

    return 0;
}
