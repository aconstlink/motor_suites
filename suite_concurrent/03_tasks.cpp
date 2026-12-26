#include <motor/concurrent/task/loose_thread_scheduler.hpp>
#include <motor/concurrent/task/task_disconnector.hpp>
#include <motor/memory/global.h>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>

using namespace motor::core::types;

int_t main( void_t )
{
    using namespace std::chrono;
    using task = motor::concurrent::task_t;
    auto const initial = motor::memory::global::get_sib();
    std::array< std::atomic< uint_t >, 6 > visits{};
    std::atomic< bool_t > valid{ true };

    auto const make_task = [ & ]( size_t const id, int_t const first = -1, int_t const second = -1 )
    {
        return motor::shared( task( [ &, id, first, second ]( task::task_funk_param_in_t )
        {
            if( ( first >= 0 && visits[ first ] != 1 ) || ( second >= 0 && visits[ second ] != 1 ) )
                valid = false;
            if( ++visits[ id ] != 1 ) valid = false;
        } ) );
    };

    // t0 --> t1 ------> t2 --> t3
    //   +--> t4 --> t5 --^
    auto root = make_task( 0 );
    auto merge = make_task( 2, 1, 5 );
    root->then( make_task( 1, 0 ) )->then( motor::share( merge ) )->then( make_task( 3, 2 ) );
    root->then( make_task( 4, 0 ) )->then( make_task( 5, 4 ) )->then( motor::move( merge ) );

    for( int_t run = 1; run <= 2; ++run )
    {
        for( auto & count : visits ) count = 0;
        {
            // Join all outstanding callbacks before inspecting or resetting the counters.
            motor::concurrent::loose_thread_scheduler scheduler;
            scheduler.init();
            scheduler.schedule( motor::share( root ) );
            auto const deadline = steady_clock::now() + seconds( 5 );
            while( visits[ 3 ] == 0 && steady_clock::now() < deadline )
            {
                scheduler.update();
                std::this_thread::yield();
            }
        }
        for( auto const & count : visits )
            if( count != 1 ) valid = false;
        if( !valid )
        {
            std::fprintf( stderr, "Invalid task order or count in run %d\n", run );
            break;
        }
    }

    motor::concurrent::task_disconnector_t::disconnect_everyting( motor::move( root ) );
    return valid && motor::memory::global::get_sib() == initial ? 0 : 1;
}
