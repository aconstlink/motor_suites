#include <motor/application/window/window.h>
#include <motor/application/window/window_message_listener.h>
#include <motor/memory/global.h>

int main()
{
    using namespace motor::application;
    auto const initial = motor::memory::global::get_sib();
    window_mtr_t win = motor::shared( window_t(), "[test] : window" );

    // Transfer the only reference to the window.
    {
        window_message_listener_mtr_t lsn =
            motor::shared( window_message_listener_t(), "[test] : in unique" );
        win->register_in( motor::unique( lsn ) );
    }
    {
        window_message_listener_mtr_t lsn =
            motor::shared( window_message_listener_t(), "[test] : out unique" );
        win->register_out( motor::unique( lsn ) );
    }

    // Give the window a second reference and release the local one.
    {
        window_message_listener_mtr_t lsn =
            motor::shared( window_message_listener_t(), "[test] : in shared" );
        win->register_in( motor::share( lsn ) );
        motor::release( motor::move( lsn ) );
    }
    {
        window_message_listener_mtr_t lsn =
            motor::shared( window_message_listener_t(), "[test] : out shared" );
        win->register_out( motor::share( lsn ) );
        motor::release( motor::move( lsn ) );
    }

    motor::release( motor::move( win ) );
    motor::memory::global::dump_to_std();
    return motor::memory::global::get_sib() == initial ? 0 : 1;
}
