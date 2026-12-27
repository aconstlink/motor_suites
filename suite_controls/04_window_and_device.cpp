#include <motor/platform/global.h>
#include <motor/application/window/window_message_listener.h>

#include <motor/controls/types/ascii_keyboard.hpp>
#include <motor/controls/types/three_mouse.hpp>

#include <motor/log/global.h>
#include <motor/memory/global.h>

#include <chrono>
#include <future>
#include <thread>

using namespace motor::core::types;

namespace
{
using mouse_t = motor::controls::types::three_mouse_t;
using keyboard_t = motor::controls::types::ascii_keyboard_t;
using listener_t = motor::application::window_message_listener_t;

void_t read_mouse( mouse_t & mouse, bool_t & show_coords )
{
    using button = mouse_t::button;

    for( auto const key : { button::left, button::right, button::middle } )
    {
        auto const state = mouse.get_component( key )->state();

        if( state != motor::controls::components::button_state::none )
        {
            motor::log::global::status( mouse_t::to_string( key ) + " mouse button " +
                                        motor::controls::components::to_string( state ) );
        }
    }

    if( mouse.is_released( button::right ) )
    {
        show_coords = !show_coords;
    }

    if( show_coords )
    {
        auto const local = mouse.get_local();
        auto const global = mouse.get_global();

        motor::log::global::status( "Local [" + motor::to_string( local.x() ) + ", " +
                                    motor::to_string( local.y() ) + "] global [" +
                                    motor::to_string( global.x() ) + ", " +
                                    motor::to_string( global.y() ) + "]" );
    }

    float_t scroll = 0.0f;

    if( mouse.get_scroll( scroll ) )
    {
        motor::log::global::status( "Scroll " + motor::to_string( scroll ) );
    }
}

bool_t read_keyboard( keyboard_t const & keyboard, motor::application::iwindow_ref_t window )
{
    using key = keyboard_t::ascii_key;
    using state = motor::controls::components::key_state;
    using motor::application::three_state;

    for( size_t i = 0; i < size_t( key::num_keys ); ++i )
    {
        auto const k = key( i );
        auto const current = keyboard.get_state( k );

        if( current != state::none )
        {
            motor::log::global::status( keyboard_t::to_string( k ) + " " +
                                        motor::controls::components::to_string( current ) );
        }
    }

    if( keyboard.get_state( key::f2 ) == state::released )
    {
        window.send_message( motor::application::show_message{ true, three_state::toggle } );
    }

    if( keyboard.get_state( key::f3 ) == state::released )
    {
        window.send_message(
            motor::application::fullscreen_message{ three_state::toggle, three_state::off } );
    }

    return keyboard.get_state( key::escape ) == state::released;
}

void_t update_window( motor::application::carrier_ptr_t const carrier )
{
    motor::application::window_info_t info;
    info.x = 100;
    info.y = 100;
    info.w = 800;
    info.h = 600;
    info.window_name = "Mouse and keyboard";

    auto listener = motor::shared( listener_t(), "Mouse and keyboard listener" );
    motor::application::iwindow_mtr_t window = carrier->create_window( info );

    window->register_out( motor::share( listener ) );
    window->send_message( motor::application::show_message{ true } );

    motor::log::global::status(
        "Right click toggles coordinates. F2 toggles the border, F3 fullscreen. Esc exits." );

    bool_t show_coords = false;
    bool_t quit = false;

    while( !quit )
    {
        std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );

        listener_t::state_vector_t events;

        if( listener->swap_and_reset( events ) )
        {
            if( events.close_changed )
            {
                break;
            }

            if( events.mouse_msg_changed )
            {
                using state = motor::application::mouse_message::state_type;

                if( events.mouse_msg.state == state::enter )
                {
                    motor::log::global::status( "Mouse entered the window" );
                }
                else if( events.mouse_msg.state == state::leave )
                {
                    motor::log::global::status( "Mouse left the window" );
                }
            }
        }

        // Read both devices on the same thread that advances their state.
        carrier->update_device_system();

        carrier->device_system()->search(
            [ & ]( motor::controls::device_borrow_t::mtr_t const device )
        {
            if( auto * const ptr = dynamic_cast< motor::controls::three_device_ptr_t >( device ) )
            {
                mouse_t mouse( ptr );
                read_mouse( mouse, show_coords );
            }
            else if( auto * const keys =
                         dynamic_cast< motor::controls::ascii_device_ptr_t >( device ) )
            {
                quit |= read_keyboard( keyboard_t( keys ), *window );
            }
        } );
    }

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
