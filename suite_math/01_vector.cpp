#include "math_test.hpp"

#include <motor/math/vector/normalization.hpp>
#include <motor/math/vector/vector2.hpp>
#include <motor/math/vector/vector2b.hpp>
#include <motor/math/vector/vector3.hpp>
#include <motor/math/vector/vector4.hpp>

using namespace motor::core::types;

namespace
{
namespace math = motor::math;
using normalized_t = math::is_normalized< math::vec2f_t >;
using unnormalized_t = math::not_normalized< math::vec2f_t >;

bool_t matches_direction( normalized_t const & direction, math::vec2f_cref_t expected )
{
    auto const & value = direction.get();

    return math_test::near( value.length(), 1.0f ) && math_test::near( value.x(), expected.x() ) &&
           math_test::near( value.y(), expected.y() );
}

bool_t matches_direction( unnormalized_t const & direction, math::vec2f_cref_t expected )
{
    return matches_direction( normalized_t( direction ), expected );
}
} // namespace

int_t main( void_t )
{
    math::vec2b_t const flags;
    math::vec3f_t const zero3;
    math::vec4f_t const zero4;
    math::vec3f_t const origin( 0.0f, 0.0f, 0.0f );

    if( flags.x() || flags.y() || !math_test::near3( zero3, origin ) ||
        !math_test::near3( zero4.xyz(), origin ) || !math_test::near( zero4.w(), 0.0f ) )
    {
        return math_test::fail( "Default vectors must contain only false or zero components." );
    }

    math::vec3f_t const source( 1.0f, 2.0f, 3.0f );
    math::vec4f_t const extended( source );
    math::vec3f_t const restored( extended );

    if( !math_test::near( extended.w(), 0.0f ) || !math_test::near3( restored, source ) )
    {
        return math_test::fail( "Extending a 3D vector must preserve XYZ and set W to zero." );
    }

    auto const direction = math::vector_is_not_normalized( math::vec2f_t( 3.0f, 4.0f ) );
    math::vec2f_t const expected( 0.6f, 0.8f );

    if( !matches_direction( direction, expected ) ||
        !math_test::near( direction.get().length(), 5.0f ) )
    {
        return math_test::fail(
            "Normalizing (3, 4) must yield (0.6, 0.8) and preserve the input." );
    }

    return 0;
}
