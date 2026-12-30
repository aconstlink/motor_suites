#pragma once

#include <motor/base/types.hpp>

#include <cmath>
#include <cstdio>

namespace math_test
{
using namespace motor::core::types;

inline bool_t near(
    float_t const actual, float_t const expected, float_t const tolerance = 1.0e-5f )
{
    return std::abs( actual - expected ) <= tolerance;
}

template < typename vector_t >
bool_t near3(
    vector_t const & actual, vector_t const & expected, float_t const tolerance = 1.0e-5f )
{
    return near( actual.x(), expected.x(), tolerance ) &&
           near( actual.y(), expected.y(), tolerance ) &&
           near( actual.z(), expected.z(), tolerance );
}

inline int_t fail( char_cptr_t const message )
{
    std::fprintf( stderr, "%s\n", message );
    return 1;
}
} // namespace math_test
