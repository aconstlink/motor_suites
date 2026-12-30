#include "memory_test.hpp"

#include <barrier>
#include <thread>

#include <motor/memory/observer.hpp>

using namespace motor::core::types;

namespace
{
bool_t check_concurrent_reads( motor::memory::observer_ref_t observer )
{
    using memory_t = motor::memory::global_t;
    constexpr size_t rounds = 64;
    std::barrier<> ready( 2 );

    // Each reader produces one allocation and one free per round.
    // Either reader may receive the events, but each event must appear exactly once.
    auto const collect = [ & ]()
    {
        size_t count = 0;

        for( size_t i = 0; i < rounds; ++i )
        {
            auto * const ptr = memory_t::alloc_raw< byte_t >( 16 );
            memory_t::dealloc_raw( ptr );

            ready.arrive_and_wait();
            count += observer.swap_and_clear().messages.size();
        }

        return count;
    };

    size_t other_count = 0;
    std::thread reader( [ & ] { other_count = collect(); } );

    auto const count = collect();
    reader.join();

    return count + other_count == 4 * rounds && observer.swap_and_clear().messages.empty();
}
} // namespace

int_t main( void_t )
{
    using memory_t = motor::memory::global_t;
    using event_t = motor::memory::observer_t::alloc_type;

    auto * const observer = memory_t::get_observer();
    if( observer == nullptr )
    {
        return memory_test::fail( "The memory observer is unavailable." );
    }

    // Discard any events recorded during startup.
    observer->swap_and_clear();
    auto const initial = memory_t::get_sib();

    constexpr size_t raw_bytes = 37;
    auto * const raw = memory_t::alloc_raw< byte_t >( raw_bytes );
    auto owner = motor::shared( uint_t( 42 ) );

    auto extra = motor::share( owner );
    motor::release( motor::move( extra ) );

    auto const allocated = observer->swap_and_clear();

    // The last release records a deallocation and leaves ref_dec at zero.
    motor::release( motor::move( owner ) );
    memory_t::dealloc_raw( raw );

    auto const freed = observer->swap_and_clear();
    auto const empty = observer->swap_and_clear();

    if( memory_t::get_sib() != initial )
    {
        return memory_test::fail( "The observed allocations were not fully released." );
    }

    if( allocated.messages.size() != 2 || allocated.messages[ 0 ].type != event_t::allocation ||
        allocated.messages[ 0 ].sib != raw_bytes ||
        allocated.messages[ 1 ].type != event_t::managed ||
        allocated.messages[ 1 ].sib != sizeof( uint_t ) )
    {
        return memory_test::fail( "Unexpected allocation types, sizes or order." );
    }

    if( allocated.ref_inc != 1 || allocated.ref_dec != 1 )
    {
        return memory_test::fail( "Expected one reference increment and one decrement." );
    }

    if( freed.messages.size() != 2 || freed.messages[ 0 ].type != event_t::deallocation ||
        freed.messages[ 0 ].sib != sizeof( uint_t ) ||
        freed.messages[ 1 ].type != event_t::deallocation || freed.messages[ 1 ].sib != raw_bytes )
    {
        return memory_test::fail(
            "Expected the managed object to be freed before the raw buffer." );
    }

    if( freed.ref_inc != 0 || freed.ref_dec != 0 )
    {
        return memory_test::fail( "The deallocation batch should contain no reference changes." );
    }

    if( !empty.messages.empty() || empty.ref_inc != 0 || empty.ref_dec != 0 )
    {
        return memory_test::fail( "The observer retained events after swap_and_clear." );
    }

    if( !check_concurrent_reads( *observer ) || memory_t::get_sib() != initial )
    {
        return memory_test::fail(
            "Concurrent reads lost or duplicated events or retained memory." );
    }

    return 0;
}
