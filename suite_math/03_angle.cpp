#include "math_test.hpp"

#include <motor/math/utility/angle.hpp>
#include <motor/math/utility/fn.hpp>

#include <cstdio>
#include <numbers>

using namespace motor::core::types;

int_t main( void_t )
{
    using angle_t = motor::math::angle< float_t >;
    constexpr float_t pi = std::numbers::pi_v< float_t >;

    angle_t const quarter_turn( 90.0f, angle_t::degrees{} );
    angle_t const half_turn( pi );

    if( !math_test::near( quarter_turn.as_radians(), pi / 2.0f ) ||
        !math_test::near( half_turn.as_degrees(), 180.0f ) )
    {
        return math_test::fail( "Degree and radian conversions disagree." );
    }

    auto const sum = half_turn + quarter_turn;
    auto const difference = quarter_turn - half_turn;

    if( !math_test::near( sum.as_radians(), 1.5f * pi ) ||
        !math_test::near( difference.as_radians(), -0.5f * pi ) )
    {
        return math_test::fail( "Unexpected sum or difference of two angles." );
    }

    angle_t const full_turn( 2.0f * pi );
    angle_t const beyond_turn( 450.0f, angle_t::degrees{} );

    if( !math_test::near( full_turn.constrained_value(), 0.0f ) ||
        !math_test::near( beyond_turn.constrained_value(), 0.5f * pi ) )
    {
        return math_test::fail( "Expected 360 and 450 degrees to wrap to 0 and 90 degrees." );
    }

    auto const wrapped = difference.constrained_value();

    if( !math_test::near( wrapped, 1.5f * pi ) )
    {
        std::fprintf( stderr, "Expected -90 degrees to wrap to 270 degrees, got %.6g degrees.\n",
            angle_t::radian_to_degree( wrapped ) );
        return 1;
    }

    angle_t const clockwise( -2.0f * pi );
    angle_t const multiple_turns( -450.0f, angle_t::degrees{} );

    if( !math_test::near( clockwise.constrained_value(), 0.0f ) ||
        !math_test::near( multiple_turns.constrained_value(), 1.5f * pi ) )
    {
        return math_test::fail( "Expected -360 and -450 degrees to wrap to 0 and 270 degrees." );
    }

    // Rounding a negative angle just below zero must not return a full turn.
    auto const small = angle_t::constrain_angle( -1.0e-8f );
    if( !( small >= 0.0f && small < 2.0f * pi ) )
    {
        return math_test::fail( "The constrained angle must be in [0, 2*pi)." );
    }

    using integer_math_t = motor::math::fn< int_t >;
    if( integer_math_t::mod( -450, 360 ) != 270 || integer_math_t::mod( -720, 360 ) != 0 )
    {
        return math_test::fail( "Integer degrees must wrap to the same range." );
    }

    return 0;
}
