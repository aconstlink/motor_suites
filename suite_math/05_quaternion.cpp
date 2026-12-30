#include "math_test.hpp"

#include <motor/math/vector/vector3.hpp>
#include <motor/math/quaternion/quaternion4.hpp>
#include <motor/math/interpolation/slerp.hpp>
#include <motor/math/utility/angle.hpp>

#include <cmath>
#include <initializer_list>

using namespace motor::core::types;

namespace
{
namespace math = motor::math;

math::vec3f_t const axis_x( 1.0f, 0.0f, 0.0f );
math::vec3f_t const axis_y( 0.0f, 1.0f, 0.0f );
math::vec3f_t const axis_z( 0.0f, 0.0f, 1.0f );

bool_t check_rotation( math::quat4f_cref_t rotation, math::vec3f_cref_t expected_x,
    math::vec3f_cref_t expected_y, math::vec3f_cref_t expected_z )
{
    return math_test::near3( rotation * axis_x, expected_x ) &&
           math_test::near3( rotation * axis_y, expected_y ) &&
           math_test::near3( rotation * axis_z, expected_z );
}
} // namespace

int_t main( void_t )
{
    using angle_t = math::angle< float_t >;
    auto const quarter_turn = angle_t::degree_to_radian( 90.0f );

    math::quat4f_t const around_x( quarter_turn, axis_x );
    if( !check_rotation( around_x, axis_x, axis_z, -axis_y ) )
    {
        return math_test::fail( "Unexpected +90 degree rotation about X." );
    }

    math::quat4f_t const around_z( quarter_turn, axis_z );
    if( !check_rotation( around_z, axis_y, -axis_x, axis_z ) )
    {
        return math_test::fail( "Unexpected +90 degree rotation about Z." );
    }

    // The component constructor takes the real part first.
    float_t constexpr diagonal = 0.70710678f;
    math::quat4f_t const inverse_x( diagonal, -diagonal, 0.0f, 0.0f );
    if( !check_rotation( inverse_x, axis_x, -axis_z, axis_y ) )
    {
        return math_test::fail( "Unexpected -90 degree rotation about X." );
    }

    math::quat4f_t const halfway( angle_t::degree_to_radian( 45.0f ), axis_x );
    math::vec3f_t const tilted_y( 0.0f, diagonal, diagonal );
    math::vec3f_t const tilted_z( 0.0f, -diagonal, diagonal );

    if( !check_rotation( halfway, axis_x, tilted_y, tilted_z ) )
    {
        return math_test::fail( "Unexpected +45 degree rotation about X." );
    }

    // Quaternion interpolation specializes linear() to SLERP. Quarter samples
    // distinguish constant angular speed from normalized linear interpolation.
    using interpolation_t = math::interpolation< math::quat4f_t >;
    math::quat4f_t const identity( 1.0f, 0.0f, 0.0f, 0.0f );

    for( float_t const t : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f } )
    {
        auto const rotation = interpolation_t::linear( identity, around_x, t );
        auto const angle = quarter_turn * t;
        math::vec3f_t const expected( 0.0f, std::cos( angle ), std::sin( angle ) );

        if( !math_test::near( rotation.length(), 1.0f ) ||
            !math_test::near3( rotation * axis_y, expected ) )
        {
            return math_test::fail( "SLERP must rotate Y about X at constant angular speed." );
        }
    }

    return 0;
}
