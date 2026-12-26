#include <motor/application/window/window.h>
#include <motor/application/window/window_message_listener.h>
#include <motor/memory/global.h>

#include <chrono>
#include <cstdio>
#include <future>
#include <thread>

namespace
{
    using namespace motor::application;

    bool receive_resize( window_message_listener_t & listener, resize_message const & expected,
        char const * receiver )
    {
        using namespace std::chrono;
        auto const deadline = steady_clock::now() + seconds( 3 );
        window_message_listener_t::state_vector state;
        while( !listener.swap_and_reset( state ) )
        {
            if( steady_clock::now() >= deadline )
            {
                std::fprintf( stderr, "%s timed out waiting for resize\n", receiver );
                return false;
            }
            std::this_thread::sleep_for( milliseconds( 1 ) );
        }

        auto const & msg = state.resize_msg;
        std::printf( "%s received %zu x %zu\n", receiver, msg.w, msg.h );
        return state.resize_changed && msg.resize && msg.w == expected.w && msg.h == expected.h;
    }
}

int main()
{
    using namespace motor::application;
    auto const initial = motor::memory::global::get_sib();

    window_mtr_t win = motor::shared( window_t(), "[test] : window" );
    window_message_listener_mtr_t in =
        motor::shared( window_message_listener_t(), "[test] : in listener" );
    window_message_listener_mtr_t out =
        motor::shared( window_message_listener_t(), "[test] : out listener" );
    win->register_in( motor::share( in ) );
    win->register_out( motor::share( out ) );

    resize_message request;
    request.resize = true;
    request.w = 800;
    request.h = 600;

    // Simulate a platform adjusting the requested client size.
    resize_message response;
    response.resize = true;
    response.w = 1024;
    response.h = 768;

    auto window_task = std::async( std::launch::async, [&]
    {
        if( !receive_resize( *in, request, "Window" ) ) return false;
        win->foreach_out( [&]( iwindow_message_listener_mtr_t listener )
        {
            listener->on_message( response );
        } );
        return true;
    } );

    auto app_task = std::async( std::launch::async, [&]
    {
        win->send_message( request );
        return receive_resize( *out, response, "App" );
    } );

    bool const window_ok = window_task.get();
    bool const app_ok = app_task.get();

    motor::release( motor::move( in ) );
    motor::release( motor::move( out ) );
    motor::release( motor::move( win ) );

    motor::memory::global::dump_to_std();
    return window_ok && app_ok && motor::memory::global::get_sib() == initial ? 0 : 1;
}
