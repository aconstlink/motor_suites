#include "memory_test.hpp"

using namespace motor::core::types;

namespace
{
struct tracked_object
{
    // Attach the counter after creation so that only the managed object is counted.
    size_t * destructions = nullptr;

    ~tracked_object( void_t ) noexcept
    {
        if( destructions != nullptr )
        {
            ++( *destructions );
        }
    }
};
motor_typedef( tracked_object );

bool_t release_reference( tracked_object_mtr_safe_t object ) noexcept
{
    return motor::release( motor::move( object ) ) == nullptr;
}
} // namespace

int_t main( void_t )
{
    using memory_t = motor::memory::global_t;
    auto const initial = memory_t::get_sib();

    // Exercise the raw managed pointer returned by the lower-level API.
    {
        size_t destructions = 0;
        auto * object = memory_t::create< tracked_object_t >();
        object->destructions = &destructions;

        auto const remaining = motor::release( motor::move( object ) );

        if( object != nullptr || remaining != nullptr || destructions != 1 ||
            memory_t::get_sib() != initial )
        {
            return memory_test::fail(
                "Direct release must destroy the managed object exactly once." );
        }
    }

    {
        size_t destructions = 0;
        auto owner = motor::shared( tracked_object_t{} );
        owner->destructions = &destructions;
        auto * const address = owner.mtr();

        // Copying a tag does not acquire a reference. Clearing it must not release the owner.
        auto alias = owner;
        alias = nullptr;

        if( alias != nullptr || owner == nullptr || destructions != 0 )
        {
            return memory_test::fail( "Assigning nullptr must clear only the copied tag." );
        }

        auto extra = motor::share( owner );
        auto const remaining = motor::release( extra );

        if( extra != nullptr || remaining.mtr() != address || destructions != 0 )
        {
            return memory_test::fail( "Releasing a named reference must clear its source." );
        }

        tracked_object_mtr_t moved = motor::move( owner );
        if( owner != nullptr || moved != address || destructions != 0 )
        {
            return memory_test::fail(
                "Moving ownership must clear the source and preserve the object." );
        }

        motor::release( motor::move( moved ) );
        if( moved != nullptr || destructions != 1 || memory_t::get_sib() != initial )
        {
            return memory_test::fail( "The new owner did not release the object exactly once." );
        }
    }

    {
        size_t destructions = 0;
        auto owner = motor::shared( tracked_object_t{} );
        owner->destructions = &destructions;

        bool_t const destroyed = release_reference( motor::share( owner ) );
        if( destroyed || owner == nullptr || destructions != 0 ||
            memory_t::get_sib() != initial + sizeof( tracked_object_t ) )
        {
            return memory_test::fail( "Releasing a shared reference must leave the owner alive." );
        }

        if( !release_reference( motor::move( owner ) ) || owner != nullptr || destructions != 1 )
        {
            return memory_test::fail( "Transferring the last reference must allow final release." );
        }

        // Regression: releasing the emptied source must be a no-op.
        auto const remaining = motor::release( motor::move( owner ) );
        if( remaining != nullptr || destructions != 1 || memory_t::get_sib() != initial )
        {
            return memory_test::fail( "Releasing an empty owner changed the object lifetime." );
        }
    }

    return 0;
}
