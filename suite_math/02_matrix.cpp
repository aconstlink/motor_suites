#include "math_test.hpp"

#include <motor/math/matrix/matrix3.hpp>
#include <motor/math/matrix/matrix4.hpp>
#include <motor/math/vector/vector3.hpp>
#include <motor/math/vector/vector4.hpp>

using namespace motor::core::types;

namespace
{
template < size_t dimension, typename matrix_t, typename vector_t >
bool_t check_identity( matrix_t const & identity, vector_t const & vector )
{
    matrix_t sample;

    for( size_t row = 0; row < dimension; ++row )
    {
        for( size_t column = 0; column < dimension; ++column )
        {
            float_t const expected = row == column ? 1.0f : 0.0f;

            if( !math_test::near( identity( row, column ), expected ) )
            {
                return false;
            }

            // Distinct entries also expose an accidental transpose.
            size_t const index = row * dimension + column;
            sample[ index ] = float_t( index + 1 );
        }
    }

    auto const transformed = identity * vector;
    for( size_t i = 0; i < dimension; ++i )
    {
        if( !math_test::near( transformed[ i ], vector[ i ] ) )
        {
            return false;
        }
    }

    auto const left = identity * sample;
    auto const right = sample * identity;

    for( size_t i = 0; i < dimension * dimension; ++i )
    {
        if( !math_test::near( left[ i ], sample[ i ] ) ||
            !math_test::near( right[ i ], sample[ i ] ) )
        {
            return false;
        }
    }

    return true;
}
} // namespace

int_t main( void_t )
{
    namespace math = motor::math;

    auto const identity3 = math::mat3f_t::make_identity();
    math::vec3f_t const vector3( 2.0f, -3.0f, 5.0f );

    if( !check_identity< 3 >( identity3, vector3 ) )
    {
        return math_test::fail( "Invalid 3x3 identity matrix or identity product." );
    }

    auto const identity4 = math::mat4f_t::make_identity();
    math::vec4f_t const vector4( 2.0f, -3.0f, 5.0f, -7.0f );

    if( !check_identity< 4 >( identity4, vector4 ) )
    {
        return math_test::fail( "Invalid 4x4 identity matrix or identity product." );
    }

    return 0;
}
