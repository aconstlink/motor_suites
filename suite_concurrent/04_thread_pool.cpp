#include <motor/concurrent/task/task_disconnector.hpp>
#include <motor/concurrent/thread_pool.hpp>
#include <motor/concurrent/semaphore.hpp>
#include <motor/memory/global.h>
#include <atomic>

using namespace motor::core::types;

namespace
{
using task = motor::concurrent::task_t;
using pool = motor::concurrent::thread_pool_t;
using semaphore = motor::concurrent::semaphore_t;

bool_t run_batch( pool & workers, size_t const count )
{
    std::atomic< size_t > executed{ 0 };
    semaphore remaining( count );
    for( size_t i = 0; i < count; ++i )
    {
        workers.schedule( motor::shared( task( [ & ]( task::task_funk_param_in_t )
        {
            ++executed;
            remaining.decrement();
        } ) ) );
    }
    remaining.wait( 0 );
    return executed == count;
}

bool_t check_shutdown( void_t )
{
    pool workers;
    workers.init();
    workers.shutdown();

    semaphore done( 1 );
    std::atomic< size_t > completed{ 0 };
    auto root = motor::shared( task( []( task::task_funk_param_in_t ) {} ) );
    auto merge = motor::shared( task( [ & ]( task::task_funk_param_in_t ) { done.decrement(); } ) );
    for( size_t i = 0; i < 4; ++i )
    {
        auto branch = motor::shared( task( [ & ]( task::task_funk_param_in_t ) { ++completed; } ) );
        root->then( motor::move( branch ) )->then( motor::share( merge ) );
    }

    workers.init();
    workers.schedule( motor::share( root ) );
    done.wait( 0 );
    workers.shutdown();
    motor::release( motor::move( merge ) );
    motor::concurrent::task_disconnector_t::disconnect_everyting( motor::move( root ) );
    return completed == 4;
}

bool_t run_nested( pool & workers )
{
    constexpr size_t width = 4;
    std::atomic< size_t > executed{ 0 };
    semaphore done( 1 );
    workers.schedule( motor::shared( task( [ & ]( task::task_funk_param_in_t )
    {
        semaphore branches( width );
        for( size_t i = 0; i < width; ++i )
        {
            workers.schedule( motor::shared( task( [ & ]( task::task_funk_param_in_t )
            {
                semaphore children( width );
                for( size_t j = 0; j < width; ++j )
                {
                    workers.schedule( motor::shared( task( [ & ]( task::task_funk_param_in_t )
                    {
                        ++executed;
                        children.decrement();
                    } ) ) );
                }
                workers.yield( [ & ] { return children != 0; } );
                branches.decrement();
            } ) ) );
        }
        workers.yield( [ & ] { return branches != 0; } );
        done.decrement();
    } ) ) );
    done.wait( 0 );
    return executed == width * width;
}
} // namespace

int_t main( void_t )
{
    auto const initial = motor::memory::global::get_sib();
    bool_t ok;
    {
        pool workers;
        workers.init();
        ok = run_batch( workers, 1 ) && run_batch( workers, 256 ) && run_nested( workers );
        workers.shutdown();
    }
    for( size_t i = 0; ok && i < 5; ++i ) ok = check_shutdown();
    return ok && motor::memory::global::get_sib() == initial ? 0 : 1;
}
