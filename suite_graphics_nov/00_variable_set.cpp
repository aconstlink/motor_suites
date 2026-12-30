#include <motor/graphics/variable/variable_set.hpp>
#include <motor/math/matrix/matrix2.hpp>
#include <motor/math/vector/vector2.hpp>
#include <motor/math/vector/vector3.hpp>
#include <motor/memory/global.h>

#include <cstdio>

using namespace motor::core::types;

namespace
{
bool_t test_variable_set( void_t )
{
    using motor::math::mat2f_t;
    using motor::math::vec2f_t;
    using motor::math::vec3f_t;

    motor::graphics::variable_set_t variables;

    if( variables.find_data_variable< float_t >( "missing" ) != nullptr ||
        variables.has_any_variable( "missing" ) )
    {
        std::fprintf( stderr, "Looking up a missing variable must leave the set unchanged.\n" );
        return false;
    }

    auto * const scale = variables.data_variable< float_t >( "scale" );
    auto * const offset = variables.data_variable< vec3f_t >( "offset" );
    auto * const basis = variables.data_variable< mat2f_t >( "basis" );

    if( !scale || !offset || !basis )
    {
        std::fprintf( stderr, "Could not create the scalar, vector or matrix variable.\n" );
        return false;
    }

    mat2f_t matrix;
    matrix.set_row( 0, vec2f_t( 1.0f, -2.0f ) );
    matrix.set_row( 1, vec2f_t( 3.0f, 4.0f ) );

    scale->set( 2.5f );
    offset->set( vec3f_t( -1.0f, 0.5f, 3.0f ) );
    basis->set( matrix );

    auto const * const found_scale = variables.find_data_variable< float_t >( "scale" );
    auto const * const found_offset = variables.find_data_variable< vec3f_t >( "offset" );
    auto const * const found_basis = variables.find_data_variable< mat2f_t >( "basis" );

    if( found_scale != scale || found_offset != offset || found_basis != basis )
    {
        std::fprintf( stderr, "Typed lookup did not return the original variables.\n" );
        return false;
    }

    if( variables.data_variable< float_t >( "scale" ) != scale || found_scale->get() != 2.5f )
    {
        std::fprintf( stderr, "Repeated access must preserve the scale variable and its value.\n" );
        return false;
    }

    auto const & translation = found_offset->get();
    if( translation.x() != -1.0f || translation.y() != 0.5f || translation.z() != 3.0f )
    {
        std::fprintf( stderr, "Unexpected offset components.\n" );
        return false;
    }

    auto const & transform = found_basis->get();
    if( transform( 0, 0 ) != 1.0f || transform( 0, 1 ) != -2.0f || transform( 1, 0 ) != 3.0f ||
        transform( 1, 1 ) != 4.0f )
    {
        std::fprintf( stderr, "Unexpected basis matrix entries.\n" );
        return false;
    }

    variables.clear();

    if( variables.has_any_variable( "scale" ) || variables.has_any_variable( "offset" ) ||
        variables.has_any_variable( "basis" ) )
    {
        std::fprintf( stderr, "Variables remained in the set after clear().\n" );
        return false;
    }

    return true;
}
} // namespace

int_t main( void_t )
{
    auto const initial = motor::memory::global_t::get_sib();
    bool_t const ok = test_variable_set();

    if( motor::memory::global_t::get_sib() != initial )
    {
        std::fprintf( stderr, "The variable set left Motor memory allocated.\n" );
        motor::memory::global_t::dump_to_std();
        return 2;
    }

    return ok ? 0 : 1;
}
