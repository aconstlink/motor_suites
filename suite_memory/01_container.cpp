#include "memory_test.hpp"

#include <motor/std/string>
#include <motor/std/vector>

using namespace motor::core::types;

int_t main( void_t )
{
    using memory_t = motor::memory::global_t;
    auto const initial = memory_t::get_sib();

    // Debug builds may allocate iterator proxies even for empty containers.
    {
        motor::string_t const text;
        motor::vector< int_t > const values;

        if( !text.empty() || !values.empty() )
        {
            return memory_test::fail( "Default containers must be empty." );
        }
    }

    if( memory_t::get_sib() != initial )
    {
        return memory_test::fail( "Empty containers left allocator bookkeeping behind." );
    }

    {
        motor::string_t text;
        auto const empty_bytes = memory_t::get_sib();

        // Exceed the inline string buffer without assuming a specific capacity.
        constexpr size_t length = 256;
        text.assign( length, 'a' );

        if( text.size() != length || memory_t::get_sib() < empty_bytes + length * sizeof( char_t ) )
        {
            return memory_test::fail( "The long string did not allocate its data through Motor." );
        }
    }

    if( memory_t::get_sib() != initial )
    {
        return memory_test::fail( "The string did not release all of its memory." );
    }

    {
        motor::vector< int_t > values;
        auto const empty_bytes = memory_t::get_sib();

        for( int_t i = 0; i < 32; ++i )
        {
            values.push_back( i );
        }

        auto const filled_bytes = memory_t::get_sib();
        if( filled_bytes < empty_bytes + values.size() * sizeof( int_t ) )
        {
            return memory_test::fail( "The vector did not allocate its elements through Motor." );
        }

        auto const requested = values.capacity() + 64;
        values.reserve( requested );

        if( values.capacity() < requested || memory_t::get_sib() <= filled_bytes ||
            values.size() != 32 )
        {
            return memory_test::fail(
                "Growing vector capacity must allocate storage and preserve size." );
        }

        for( size_t i = 0; i < values.size(); ++i )
        {
            if( values[ i ] != int_t( i ) )
            {
                return memory_test::fail( "Vector growth changed an element." );
            }
        }
    }

    if( memory_t::get_sib() != initial )
    {
        return memory_test::fail( "The vector did not release all of its memory." );
    }

    return 0;
}
