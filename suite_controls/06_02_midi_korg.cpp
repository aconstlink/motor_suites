#include <motor/platform/global.h>
#include <motor/controls/system.h>
#include <motor/controls/midi/layouts/korg_layouts.hpp>
#include <motor/log/global.h>
#include <motor/memory/global.h>

#include <chrono>
#include <thread>

using namespace motor::core::types;

namespace
{
using midi_device = motor::controls::midi_device_borrow_t::mtr_t;
using button_state = motor::controls::components::button_state;

void_t test_nanokontrol2( midi_device const device )
{
    using layout = motor::controls::midi::layouts::korg_nanokontrol2_t;
    using button = layout::button;
    using slider = layout::slider;
    using knob = layout::knob;
    using led = layout::led;

    layout midi( device );
    auto const & name = device->name();

    bool_t any_down = false;
    bool_t buttons_changed = false;

    for( size_t i = size_t( button::button_1 ); i < size_t( button::num_buttons ); ++i )
    {
        auto const state = midi.get_state( static_cast< button >( i ) );

        if( state == button_state::pressed || state == button_state::pressing )
        {
            any_down = true;
        }

        if( state == button_state::pressed || state == button_state::released )
        {
            buttons_changed = true;
            motor::log::global_t::status( name + " button [" + motor::to_string( i ) + "] " +
                                          motor::controls::components::to_string( state ) );
        }
    }

    // Releasing one button must leave the LEDs on while another button is held.
    if( buttons_changed )
    {
        for( size_t i = size_t( led::led_1 ); i < size_t( led::num_leds ); ++i )
        {
            midi.set( static_cast< led >( i ), any_down );
        }
    }

    for( size_t i = size_t( slider::slider_1 ); i < size_t( slider::num_sliders ); ++i )
    {
        auto const control = static_cast< slider >( i );

        if( midi.has_changed( control ) )
        {
            motor::log::global_t::status( name + " slider [" + motor::to_string( i ) + "] " +
                                          motor::to_string( midi.get_value( control ) ) );
        }
    }

    for( size_t i = size_t( knob::knob_1 ); i < size_t( knob::num_knobs ); ++i )
    {
        auto const control = static_cast< knob >( i );

        if( midi.has_changed( control ) )
        {
            motor::log::global_t::status( name + " knob [" + motor::to_string( i ) + "] " +
                                          motor::to_string( midi.get_value( control ) ) );
        }
    }
}

void_t test_nanopad2( midi_device const device )
{
    using layout = motor::controls::midi::layouts::korg_nanopad2_t;
    using button = layout::button;
    using pad = layout::pad;

    layout const midi( device );
    auto const & name = device->name();

    for( size_t i = size_t( button::button_1 ); i < size_t( button::num_buttons ); ++i )
    {
        auto const state = midi.get_state( static_cast< button >( i ) );

        if( state == button_state::pressed || state == button_state::released )
        {
            motor::log::global_t::status( name + " button [" + motor::to_string( i ) + "] " +
                                          motor::controls::components::to_string( state ) );
        }
    }

    if( midi.get_state( pad::pad_1 ) != motor::controls::components::touch_state::none )
    {
        auto const position = midi.get_value( pad::pad_1 );

        motor::log::global_t::status( name + " pad [" + motor::to_string( position.x() ) + ", " +
                                      motor::to_string( position.y() ) + "]" );
    }
}

void_t process_device( motor::controls::device_borrow_t::mtr_t const device )
{
    auto * const midi = dynamic_cast< midi_device >( device );
    if( midi == nullptr )
    {
        return;
    }

    auto const & name = midi->name();
    if( name != "nanoKONTROL2" && name != "nanoPAD2" )
    {
        return;
    }

    auto const [ changed, plugged ] = midi->plug_state();
    if( changed )
    {
        motor::log::global_t::status( name + ( plugged ? " connected" : " disconnected" ) );
    }

    if( name == "nanoKONTROL2" )
    {
        test_nanokontrol2( midi );
    }
    else
    {
        test_nanopad2( midi );
    }
}
} // namespace

int_t main( void_t )
{
    using namespace std::chrono;

    motor::application::carrier_mtr_t carrier = motor::platform::global_t::create_carrier();
    auto * const devices = carrier->device_system();

    auto const deadline = steady_clock::now() + seconds( 100 );

    while( steady_clock::now() < deadline )
    {
        devices->update();
        devices->search( process_device );

        std::this_thread::sleep_for( milliseconds( 20 ) );
    }

    motor::release( motor::move( carrier ) );

    motor::log::global_t::deinit();
    motor::memory::global_t::dump_to_std();

    return 0;
}
