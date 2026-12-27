#include <motor/controls/system.h>
#include <motor/controls/types/ascii_keyboard.hpp>
#include <motor/controls/types/three_mouse.hpp>
#include <motor/memory/global.h>

#include <cstdio>

using namespace motor::core::types;

namespace
{
using mouse_t = motor::controls::types::three_mouse_t;
using keyboard_t = motor::controls::types::ascii_keyboard_t;
using button_state = motor::controls::components::button_state;
using key_state = motor::controls::components::key_state;

class dummy_module final : public motor::controls::imodule
{
    motor::controls::three_device_mtr_safe_t _mouse =
        motor::shared( motor::controls::three_device_t() );
    motor::controls::ascii_device_mtr_safe_t _keyboard =
        motor::shared( motor::controls::ascii_device_t() );

  public:

    dummy_module() = default;
    dummy_module( dummy_module const & ) = delete;
    dummy_module( dummy_module && ) noexcept = default;

    ~dummy_module() noexcept override
    {
        release();
    }

    void_t search( search_funk_t const visit ) noexcept override
    {
        // The module owns both devices. A visitor may retain its own reference.
        visit( _mouse.mtr() );
        visit( _keyboard.mtr() );
    }

    void_t update( void_t ) noexcept override
    {
        _mouse->update_all();
        _keyboard->update_all();
    }

    void_t release( void_t ) noexcept override
    {
        motor::release( motor::move( _mouse ) );
        motor::release( motor::move( _keyboard ) );
    }
};

bool_t check_inputs( motor::controls::system_t & system, mouse_t & mouse, keyboard_t & keyboard )
{
    constexpr auto right = mouse_t::button::right;
    constexpr auto space = keyboard_t::ascii_key::space;

    auto * const button = mouse.get_component( right );
    auto * const scroll = mouse.get_scroll_component();

    if( !button || !scroll )
    {
        std::fprintf( stderr, "Missing mouse component.\n" );
        return false;
    }

    auto const matches = [ & ]( button_state const expected_button, key_state const expected_key )
    {
        if( button->state() != expected_button || keyboard.get_state( space ) != expected_key )
        {
            std::fprintf( stderr, "Expected right button %s and space key %s.\n",
                motor::controls::components::to_string( expected_button ).c_str(),
                motor::controls::components::to_string( expected_key ).c_str() );
            return false;
        }

        return true;
    };

    if( !matches( button_state::none, key_state::none ) )
    {
        return false;
    }

    // Inject a single press and a scroll event in the same frame.
    *button = button_state::pressed;
    keyboard.set_state( space, key_state::pressed );
    *scroll = 1.0f;

    float_t delta = 0.0f;

    if( !mouse.get_scroll( delta ) || delta != 1.0f )
    {
        std::fprintf( stderr, "Expected one scroll step.\n" );
        return false;
    }

    if( !matches( button_state::pressed, key_state::pressed ) )
    {
        return false;
    }

    // Held inputs persist, but scroll is relative to the current frame.
    system.update();

    if( mouse.get_scroll( delta ) || delta != 0.0f )
    {
        std::fprintf( stderr, "Scroll did not reset after update.\n" );
        return false;
    }

    if( !matches( button_state::pressing, key_state::pressing ) )
    {
        return false;
    }

    *button = button_state::released;
    keyboard.set_state( space, key_state::released );

    if( !matches( button_state::released, key_state::released ) )
    {
        return false;
    }

    system.update();

    return matches( button_state::none, key_state::none );
}

bool_t test_devices( void_t )
{
    motor::controls::system_t system;
    system.add_module( motor::shared( dummy_module() ) );

    motor::controls::three_device_mtr_t mouse = nullptr;
    motor::controls::ascii_device_mtr_t keyboard = nullptr;

    system.search( [ & ]( motor::controls::device_borrow_t::mtr_t const device )
    {
        if( auto * const mouse_ptr = dynamic_cast< motor::controls::three_device_mtr_t >( device ) )
        {
            mouse = motor::share( mouse_ptr );
        }
        else if( auto * const keyboard_ptr =
                     dynamic_cast< motor::controls::ascii_device_mtr_t >( device ) )
        {
            keyboard = motor::share( keyboard_ptr );
        }
    } );

    bool_t ok = false;

    if( mouse && keyboard )
    {
        mouse_t mouse_layout( mouse );
        keyboard_t keyboard_layout( keyboard );

        ok = check_inputs( system, mouse_layout, keyboard_layout );
    }
    else
    {
        std::fprintf( stderr, "Device search must find both mouse and keyboard.\n" );
    }

    motor::release( motor::move( keyboard ) );
    motor::release( motor::move( mouse ) );

    return ok;
}
} // namespace

int_t main( void_t )
{
    auto const initial = motor::memory::global::get_sib();
    bool_t const ok = test_devices();

    if( motor::memory::global::get_sib() != initial )
    {
        motor::memory::global::dump_to_std();
        return 2;
    }

    return ok ? 0 : 1;
}
