#include <motor/controls/types/ascii_keyboard.hpp>
#include <motor/controls/types/game_controller.hpp>
#include <motor/controls/mapping.hpp>
#include <motor/memory/global.h>

#include <cstdio>

using namespace motor::core::types;

namespace
{
using keyboard_t = motor::controls::types::ascii_keyboard_t;
using controller_t = motor::controls::types::game_controller_t;
using mapping_t =
    motor::controls::mapping< motor::controls::game_device_t, motor::controls::ascii_device_t >;

using key = keyboard_t::ascii_key;
using button = controller_t::button;
using key_state = motor::controls::components::key_state;
using button_state = motor::controls::components::button_state;
using stick_state = motor::controls::components::stick_state;

bool_t configure( mapping_t & mapping )
{
    using input = controller_t::input_component;
    using detail = motor::controls::mapping_detail;

    auto const space = keyboard_t::ascii_key_to_input_component( key::space );
    auto const left = keyboard_t::ascii_key_to_input_component( key::a );
    auto const right = keyboard_t::ascii_key_to_input_component( key::d );

    return mapping.insert( input::jump, space ) &&
           mapping.insert( input::movement, left, detail::negative_x ) &&
           mapping.insert( input::movement, right, detail::positive_x );
}

bool_t check_controller( controller_t const & controller, button_state const jump,
    float_t const strength, stick_state const movement, float_t const x )
{
    float_t value = 0.0f;

    if( !controller.is( button::jump, jump, value ) || value != strength )
    {
        std::fprintf( stderr, "Unexpected jump state or strength.\n" );
        return false;
    }

    if( !controller.is( button::shoot, button_state::none, value ) || value != 0.0f )
    {
        std::fprintf( stderr, "Unmapped shoot button changed.\n" );
        return false;
    }

    motor::math::vec2f_t axis;

    if( !controller.is( controller_t::directional::movement, movement, axis ) || axis.x() != x ||
        axis.y() != 0.0f )
    {
        std::fprintf( stderr, "Expected movement (%g, 0) and matching stick state.\n", x );
        return false;
    }

    return true;
}

bool_t test_mapping( void_t )
{
    motor::controls::ascii_device_t source;
    motor::controls::game_device_t target;

    keyboard_t keyboard( &source );
    controller_t const controller( &target );

    // Motor takes the destination first. Both devices outlive the mapping.
    mapping_t mapping( "Keyboard to game controller", &target, &source );

    if( !configure( mapping ) )
    {
        std::fprintf( stderr, "Could not bind Space, A and D.\n" );
        return false;
    }

    // Advance the previous frame before injecting a new key event.
    // A frame without an event lets the devices handle holding and returning to idle.
    auto const advance = [ & ]( key const k = key::none, key_state const event = key_state::none )
    {
        source.update_all();

        if( k != key::none )
        {
            keyboard.set_state( k, event );
            keyboard.set_value( k, event == key_state::pressed ? 1.0f : 0.0f );
        }

        target.update_all();
        mapping.update();
    };

    auto const idle = [ & ]
    {
        return check_controller( controller, button_state::none, 0.0f, stick_state::none, 0.0f );
    };

    advance();
    bool_t ok = idle();

    // Space controls jump without moving the stick.
    advance( key::space, key_state::pressed );
    ok &= check_controller( controller, button_state::pressed, 1.0f, stick_state::none, 0.0f );

    advance();
    ok &= check_controller( controller, button_state::pressing, 1.0f, stick_state::none, 0.0f );

    advance( key::space, key_state::released );
    ok &= check_controller( controller, button_state::released, 0.0f, stick_state::none, 0.0f );

    advance();
    ok &= idle();

    // Exercise each direction independently, including the release frame.
    for( auto const direction : { key::a, key::d } )
    {
        float_t const x = direction == key::a ? -1.0f : 1.0f;

        advance( direction, key_state::pressed );
        ok &= check_controller( controller, button_state::none, 0.0f, stick_state::tilted, x );

        advance();
        ok &= check_controller( controller, button_state::none, 0.0f, stick_state::tilting, x );

        advance( direction, key_state::released );
        ok &= check_controller( controller, button_state::none, 0.0f, stick_state::untilted, 0.0f );

        advance();
        ok &= idle();
    }

    return ok;
}
} // namespace

int_t main( void_t )
{
    auto const initial = motor::memory::global::get_sib();
    bool_t const ok = test_mapping();

    if( motor::memory::global::get_sib() != initial )
    {
        motor::memory::global::dump_to_std();
        return 2;
    }

    return ok ? 0 : 1;
}
