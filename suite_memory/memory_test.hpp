#pragma once

#include <motor/memory/global.h>

#include <cstdio>

namespace memory_test
{
using namespace motor::core::types;

inline int_t fail( char_cptr_t const message )
{
    std::fprintf( stderr, "%s\n", message );
    motor::memory::global_t::dump_to_std();
    return 1;
}
} // namespace memory_test
