#include <motor/platform/global.h>
#include <motor/application/window/window_message_listener.h>
#include <motor/controls/types/xbox_controller.hpp>

#include <motor/log/global.h>
#include <motor/memory/global.h>

#include <chrono>
#include <future>
#include <thread>
#include <tuple>

using namespace motor::core::types;

namespace
{
using controller_t = motor::controls::types::xbox_controller_t;
using button_state = motor::controls::components::button_state;
using listener_t = motor::application::window_message_listener_t;

void_t read_buttons( controller_t const & controller )
{
    auto const report = [ & ]( char_cptr_t const group, auto const button )
    {
        auto const state = controller.get_component( button )->state();

        if( state != button_state::none )
        {
            motor::log::global::status( group + controller_t::to_string( button ) + " " +
                                        motor::controls::components::to_string( state ) );
        }
    };

    using button = controller_t::button;
    using dpad = controller_t::dpad;

    for( auto const key :
        { button::start, button::back, button::a, button::b, button::x, button::y } )
    {
        report( "Button ", key );
    }

    for( auto const direction : { dpad::left, dpad::right, dpad::up, dpad::down } )
    {
        report( "D-pad ", direction );
    }

    report( "Shoulder ", controller_t::shoulder::left );
    report( "Shoulder ", controller_t::shoulder::right );

    report( "Thumb ", controller_t::thumb::left );
    report( "Thumb ", controller_t::thumb::right );
}

void_t read_stick( controller_t const & controller, controller_t::stick const side )
{
    using state = motor::controls::components::stick_state;

    auto const * stick = controller.get_component( side );
    char_cptr_t action = nullptr;

    switch( stick->state() )
    {
    case state::tilted:
        action = " tilted";
        break;

    case state::tilting:
        action = " tilting";
        break;

    case state::untilted:
        action = " untilted";
        break;

    default:
        return;
    }

    auto const & value = stick->value();

    motor::log::global::status( "Stick " + controller_t::to_string( side ) + action + " [" +
                                motor::to_string( value.x() ) + ", " +
                                motor::to_string( value.y() ) + "]" );
}

void_t read_trigger( controller_t & controller, controller_t::trigger const trigger,
    controller_t::vibrator const motor_side )
{
    auto const * input = controller.get_component( trigger );
    auto const state = input->state();

    if( state == button_state::none )
    {
        return;
    }

    float_t const strength = state == button_state::released ? 0.0f : input->value();
    controller.set_motor( motor_side, strength );

    motor::log::global::status( "Trigger " + controller_t::to_string( trigger ) + " " +
                                motor::controls::components::to_string( state ) + " [" +
                                motor::to_string( strength ) + "]" );
}

void_t update_window( motor::application::carrier_ptr_t const carrier )
{
    motor::application::window_info_t info;
    info.x = 100;
    info.y = 100;
    info.w = 800;
    info.h = 600;
    info.window_name = "Xbox controller";

    auto listener = motor::shared( listener_t(), "Gamepad listener" );
    motor::application::iwindow_mtr_t window = carrier->create_window( info );

    window->register_out( motor::share( listener ) );
    window->send_message( motor::application::show_message{ true } );

    motor::log::global::status(
        "Press either trigger to drive the corresponding vibration motor." );

    bool_t quit = false;

    while( !quit )
    {
        std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );

        listener_t::state_vector_t events;
        quit = listener->swap_and_reset( events ) && events.close_changed;

        // XInput exposes slots even when the controller is unplugged.
        carrier->update_device_system();

        carrier->device_system()->search(
            [ & ]( motor::controls::device_borrow_t::mtr_t const device )
        {
            auto * const pad = dynamic_cast< motor::controls::xbc_device_ptr_t >( device );

            if( !pad || !std::get< 1 >( pad->plug_state() ) )
            {
                return;
            }

            controller_t controller( pad );
            using vibrator = controller_t::vibrator;

            if( quit )
            {
                controller.set_motor( vibrator::left, 0.0f );
                controller.set_motor( vibrator::right, 0.0f );
                return;
            }

            read_buttons( controller );

            read_stick( controller, controller_t::stick::left );
            read_stick( controller, controller_t::stick::right );

            read_trigger( controller, controller_t::trigger::left, vibrator::left );
            read_trigger( controller, controller_t::trigger::right, vibrator::right );
        } );
    }

    // Flush the zero vibration values before releasing the carrier.
    carrier->update_device_system();

    motor::release( motor::move( window ) );
    motor::release( motor::move( listener ) );

    carrier->close();
}
} // namespace

int_t main( void_t )
{
    motor::application::carrier_mtr_t carrier = motor::platform::global_t::create_carrier();

    auto update = std::async( std::launch::async, update_window, carrier );
    auto const result = carrier->exec();
    update.get();

    motor::release( motor::move( carrier ) );

    motor::log::global::deinit();
    motor::memory::global::dump_to_std();

    return result;
}
