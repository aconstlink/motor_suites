#include <motor/concurrent/thread_pool.hpp>
#include <motor/concurrent/semaphore.hpp>
#include <motor/memory/global.h>
#include <atomic>

namespace
{
    using task = motor::concurrent::task_t;
    using pool = motor::concurrent::thread_pool_t;
    using semaphore = motor::concurrent::semaphore_t;

    bool run_batch( pool & workers, size_t count )
    {
        std::atomic_size_t executed{ 0 };
        semaphore remaining( count );
        for( size_t i = 0; i < count; ++i )
        {
            workers.schedule( motor::shared( task( [&]( task::task_funk_param_in_t )
            {
                ++executed;
                remaining.decrement();
            } ) ) );
        }
        remaining.wait( 0 );
        return executed == count;
    }

    bool run_nested( pool & workers )
    {
        constexpr size_t width = 4;
        std::atomic_size_t executed{ 0 };
        semaphore done( 1 );
        workers.schedule( motor::shared( task( [&]( task::task_funk_param_in_t )
        {
            semaphore branches( width );
            for( size_t i = 0; i < width; ++i )
            {
                workers.schedule( motor::shared( task( [&]( task::task_funk_param_in_t )
                {
                    semaphore children( width );
                    for( size_t j = 0; j < width; ++j )
                    {
                        workers.schedule( motor::shared( task( [&]( task::task_funk_param_in_t )
                        {
                            ++executed;
                            children.decrement();
                        } ) ) );
                    }
                    workers.yield( [&] { return children != 0; } );
                    branches.decrement();
                } ) ) );
            }
            workers.yield( [&] { return branches != 0; } );
            done.decrement();
        } ) ) );
        done.wait( 0 );
        return executed == width * width;
    }
}

int main()
{
    auto const initial = motor::memory::global::get_sib();
    bool ok;
    {
        pool workers;
        workers.init();
        ok = run_batch( workers, 1 ) && run_batch( workers, 256 ) && run_nested( workers );
        workers.shutdown();
    }
    return ok && motor::memory::global::get_sib() == initial ? 0 : 1;
}
