#include "math_test.hpp"

#include <motor/math/vector/vector3.hpp>
#include <motor/math/spline/linear_bezier_spline.hpp>
#include <motor/math/spline/cubic_hermit_spline.hpp>
#include <motor/math/animation/keyframe_sequence.hpp>

#include <initializer_list>

using namespace motor::core::types;

namespace
{
using motor::math::evaluation_result;
using motor::math::vec3f_t;

using linear_spline_t = motor::math::linear_bezier_spline< vec3f_t >;
using hermite_spline_t = motor::math::cubic_hermit_spline< vec3f_t >;
} // namespace

int_t main( void_t )
{
    {
        vec3f_t const start( 0.0f, 0.0f, 0.0f );
        vec3f_t const end( 1.0f, 1.0f, 0.0f );

        linear_spline_t const spline{
            start, vec3f_t( 1.0f, 0.0f, 0.0f ), vec3f_t( 0.0f, 1.0f, 0.0f ), end };

        if( !math_test::near3( spline( -0.1f ), start ) ||
            !math_test::near3( spline( 1.1f ), end ) )
        {
            return math_test::fail( "The linear spline did not clamp to its endpoints." );
        }

        if( !math_test::near3( spline( 1.0f / 3.0f ), vec3f_t( 1.0f, 0.0f, 0.0f ) ) ||
            !math_test::near3( spline( 2.0f / 3.0f ), vec3f_t( 0.0f, 1.0f, 0.0f ) ) )
        {
            return math_test::fail( "The linear spline missed an interior knot." );
        }

        // Sample the middle of each of the three segments.
        if( !math_test::near3( spline( 1.0f / 6.0f ), vec3f_t( 0.5f, 0.0f, 0.0f ) ) ||
            !math_test::near3( spline( 0.5f ), vec3f_t( 0.5f, 0.5f, 0.0f ) ) ||
            !math_test::near3( spline( 5.0f / 6.0f ), vec3f_t( 0.5f, 1.0f, 0.0f ) ) )
        {
            return math_test::fail( "Unexpected midpoint on the linear spline." );
        }
    }

    {
        using remap = motor::math::time_remap_funk_type;
        motor::math::keyframe_sequence< hermite_spline_t > sequence( remap::cycle );

        vec3f_t const start( 0.0f, 0.0f, 0.0f );
        vec3f_t const end( 8.0f, 0.0f, 0.0f );
        vec3f_t value;

        if( sequence( 0, value ) != evaluation_result::invalid )
        {
            return math_test::fail( "An empty sequence has no time interval." );
        }

        if( !sequence.insert( { 2000, end } ) ||
            sequence( 2000, value ) != evaluation_result::invalid )
        {
            return math_test::fail( "A single keyframe cannot be cycled." );
        }

        if( sequence.insert( { 2000, start } ) || sequence.get_num_keyframes() != 1 ||
            sequence.get_spline().ncp() != 1 ||
            !math_test::near3( sequence.front().get_value(), end ) )
        {
            return math_test::fail(
                "A duplicate timestamp must leave the original keyframe intact." );
        }

        // Insert the second point before the first. Sample away from the midpoint
        // so that the tangent lengths affect the result.
        sequence.set_time_remapping( remap::none );
        if( !sequence.insert( { 1000, start } ) ||
            sequence( 1250, value ) != evaluation_result::in_range ||
            !math_test::near3( value, vec3f_t( 1.625f, 0.0f, 0.0f ) ) )
        {
            return math_test::fail(
                "Prepending a second point produced incorrect Hermite tangents." );
        }
    }

    {
        using sequence_t = motor::math::keyframe_sequence< hermite_spline_t >;

        sequence_t::keyframe_t const frames[] = { { 500, vec3f_t( -1.0f, -1.0f, -1.0f ) },
            { 1000, vec3f_t( 1.0f, 0.0f, 0.0f ) }, { 2000, vec3f_t( 0.0f, 0.0f, 1.0f ) },
            { 3000, vec3f_t( 0.0f, 1.0f, 0.0f ) }, { 4000, vec3f_t( 1.0f, 1.0f, 1.0f ) } };

        // Inserting 2000 ms last shifts both later keyframes and their tangents.
        sequence_t sequence;
        for( size_t const index : { 0u, 1u, 4u, 3u, 2u } )
        {
            if( !sequence.insert( frames[ index ] ) )
            {
                return math_test::fail( "Could not insert a Hermite keyframe." );
            }
        }

        if( sequence.insert( { 2000, vec3f_t( 2.0f, 2.0f, 2.0f ) } ) ||
            sequence.get_num_keyframes() != 5 || sequence.get_spline().ncp() != 5 )
        {
            return math_test::fail( "A duplicate timestamp changed the Hermite sequence." );
        }

        vec3f_t value;
        for( size_t i = 0; i < sequence.get_num_keyframes(); ++i )
        {
            auto const time = frames[ i ].get_time();

            if( sequence[ i ].get_time() != time ||
                sequence( time, value ) != evaluation_result::in_range ||
                !math_test::near3( value, frames[ i ].get_value() ) )
            {
                return math_test::fail(
                    "The Hermite sequence did not reproduce a sorted keyframe." );
            }
        }

        if( sequence( 1500, value ) != evaluation_result::in_range ||
            !math_test::near3( value, vec3f_t( 0.5f, 0.0f, 0.5f ) ) )
        {
            return math_test::fail( "Unexpected Hermite interpolation at 1500 ms." );
        }

        if( sequence( 0, value ) != evaluation_result::out_of_range ||
            !math_test::near3( value, frames[ 0 ].get_value() ) ||
            sequence( 4100, value ) != evaluation_result::out_of_range ||
            !math_test::near3( value, frames[ 4 ].get_value() ) )
        {
            return math_test::fail( "Expected the nearest keyframe outside the time range." );
        }
    }

    {
        motor::math::keyframe_sequence< linear_spline_t > sequence;

        for( motor::math::time_ms_t time = 0; time < 100; ++time )
        {
            if( !sequence.insert( { time, vec3f_t( float_t( time ), 0.0f, 0.0f ) } ) )
            {
                return math_test::fail( "Could not append a linear keyframe." );
            }
        }

        if( sequence.get_num_keyframes() != 100 )
        {
            return math_test::fail( "Expected 100 linear keyframes." );
        }

        for( size_t const index : { 0u, 11u, 50u, 99u } )
        {
            auto const frame = sequence[ index ];
            if( frame.get_time() != index ||
                !math_test::near3( frame.get_value(), vec3f_t( float_t( index ), 0.0f, 0.0f ) ) )
            {
                return math_test::fail( "Growing the sequence changed a linear keyframe." );
            }
        }
    }

    return 0;
}
