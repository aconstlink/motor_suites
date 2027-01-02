#pragma once

#include <motor/base/types.hpp>

#include <cmath>
#include <cstdio>

namespace noise_test
{
using namespace motor::core::types;

inline bool_t near(
    float_t const actual, float_t const expected, float_t const tolerance = 1.0e-5f )
{
    return std::abs( actual - expected ) <= tolerance;
}

inline int_t fail( char_cptr_t const message )
{
    std::fprintf( stderr, "%s\n", message );
    return 1;
}
} // namespace noise_test
