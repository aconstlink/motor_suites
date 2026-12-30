#include "math_test.hpp"

#include <motor/math/camera/3d/camera_util.hpp>
#include <motor/math/matrix/matrix3.hpp>
#include <motor/math/matrix/matrix4.hpp>
#include <motor/math/utility/3d/ortho_basis.hpp>
#include <motor/math/vector/vector3.hpp>

using namespace motor::core::types;

namespace
{
namespace math = motor::math;

bool_t check_basis( math::vec3f_cref_t direction, math::vec3f_cref_t right, math::vec3f_cref_t up )
{
    math::mat3f_t basis;
    math::m3d::orthonormal_basis< float_t >::create( direction, basis );

    auto const x = basis.column( 0 );
    auto const y = basis.column( 1 );
    auto const z = basis.column( 2 );

    if( !math_test::near( x.length(), 1.0f ) || !math_test::near( y.length(), 1.0f ) ||
        !math_test::near( z.length(), 1.0f ) )
    {
        return false;
    }

    if( !math_test::near( x.dot( y ), 0.0f ) || !math_test::near( y.dot( z ), 0.0f ) ||
        !math_test::near( z.dot( x ), 0.0f ) )
    {
        return false;
    }

    return math_test::near3( x, right ) && math_test::near3( y, up ) &&
           math_test::near3( z, direction ) && math_test::near3( x.crossed( y ), z );
}
} // namespace

int_t main( void_t )
{
    math::vec3f_t const x( 1.0f, 0.0f, 0.0f );
    math::vec3f_t const y( 0.0f, 1.0f, 0.0f );
    math::vec3f_t const z( 0.0f, 0.0f, 1.0f );

    if( !check_basis( z, x, y ) )
    {
        return math_test::fail( "Expected the identity basis for +Z." );
    }

    if( !check_basis( -z, -x, y ) )
    {
        return math_test::fail( "The -Z basis must also reverse the X axis." );
    }

    // The default up vector is parallel to the direction, so the basis uses +Z as up.
    if( !check_basis( y, -x, z ) )
    {
        return math_test::fail( "Expected a right-handed basis with +Z as up for +Y." );
    }

    math::vec3f_t const inclined( 0.0f, 0.6f, 0.8f );
    math::vec3f_t const up( 0.0f, 0.8f, -0.6f );

    if( !check_basis( inclined, x, up ) )
    {
        return math_test::fail( "Expected an orthonormal frame for an inclined direction." );
    }

    math::vec3f_t const position( 0.0f, 0.0f, 500.0f );
    math::vec3f_t const origin( 0.0f, 0.0f, 0.0f );
    math::mat4f_t camera;
    math::m3d::camera_util< float_t >::create_lookat( position, origin, camera );

    // The third column is the normalized vector from the target to the eye.
    if( !math_test::near3( camera.column3( 0 ), x ) ||
        !math_test::near3( camera.column3( 1 ), y ) || !math_test::near3( camera.column3( 2 ), z ) )
    {
        return math_test::fail( "Unexpected orientation for a camera looking along -Z." );
    }

    if( !math_test::near3( camera.column3( 3 ), position ) ||
        !math_test::near3( camera.row3( 3 ), origin ) || !math_test::near( camera[ 15 ], 1.0f ) )
    {
        return math_test::fail( "Unexpected translation or last row of the camera matrix." );
    }

    return 0;
}
