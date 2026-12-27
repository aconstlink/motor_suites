#include <motor/platform/global.h>
#include <motor/controls/system.h>
#include <motor/controls/midi/midi_observer.hpp>
#include <motor/log/global.h>
#include <motor/memory/global.h>

#include <chrono>
#include <thread>

using namespace motor::core::types;

int_t main( void_t )
{
    using namespace std::chrono;

    motor::application::carrier_mtr_t carrier = motor::platform::global_t::create_carrier();
    auto * const devices = carrier->device_system();

    motor::controls::midi_observer_mtr_t observer =
        motor::shared( motor::controls::midi_observer_t() );

    devices->install( observer );

    auto const deadline = steady_clock::now() + seconds( 100 );

    while( steady_clock::now() < deadline )
    {
        devices->update();

        std::this_thread::sleep_for( milliseconds( 20 ) );
    }

    motor::release( motor::move( carrier ) );
    motor::release( motor::move( observer ) );

    motor::log::global_t::deinit();
    motor::memory::global_t::dump_to_std();

    return 0;
}
