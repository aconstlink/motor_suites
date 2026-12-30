#include <motor/graphics/variable/variable_set.hpp>
#include <motor/graphics/variable/wire_variable_input_bridge.hpp>
#include <motor/graphics/variable/wire_variable_output_bridge.hpp>

#include <motor/math/matrix/matrix2.hpp>
#include <motor/math/vector/vector2.hpp>
#include <motor/memory/global.h>
#include <motor/wire/slot/sheet.hpp>

#include <cstdio>
#include <utility>

using namespace motor::core::types;

namespace
{
namespace gfx = motor::graphics;
namespace wire = motor::wire;
using motor::math::mat2f_t;
using motor::math::vec2f_t;

bool_t fail( char_cptr_t const message )
{
    std::fprintf( stderr, "%s\n", message );
    return false;
}

gfx::data_variable< float_t > * setup_variables( gfx::variable_set_ref_t variables )
{
    auto * const scale = variables.data_variable< float_t >( "scale" );
    auto * const offset = variables.data_variable< vec2f_t >( "offset" );
    auto * const rotation = variables.data_variable< mat2f_t >( "rotation" );

    if( !scale || !offset || !rotation )
    {
        return nullptr;
    }

    scale->set( 1.0f );
    offset->set( vec2f_t( 2.0f, 3.0f ) );
    rotation->set( mat2f_t::make_rotation_matrix( 0.0f, 1.0f ) );

    return scale;
}

bool_t initial_values( float_t const scale, vec2f_t const & offset, mat2f_t const & rotation )
{
    return scale == 1.0f && offset.x() == 2.0f && offset.y() == 3.0f && rotation( 0, 0 ) == 0.0f &&
           rotation( 0, 1 ) == -1.0f && rotation( 1, 0 ) == 1.0f && rotation( 1, 1 ) == 0.0f;
}

bool_t test_input_bridge( void_t )
{
    gfx::variable_set_t variables;
    auto const * const scale = setup_variables( variables );
    if( !scale )
    {
        return fail( "Could not create the input bridge variables." );
    }

    gfx::wire_variable_input_bridge_t bridge( motor::shared( std::move( variables ) ) );
    auto & inputs = bridge.borrow_inputs();

    auto * const input = inputs.borrow_by_cast< wire::input_slot< float_t > >( "scale" );
    auto const * const offset = inputs.borrow_by_cast< wire::input_slot< vec2f_t > >( "offset" );
    auto const * const rotation =
        inputs.borrow_by_cast< wire::input_slot< mat2f_t > >( "rotation" );

    if( !input || !offset || !rotation ||
        !initial_values( input->get_value(), offset->get_value(), rotation->get_value() ) )
    {
        return fail( "Unexpected input slot type or initial value." );
    }

    auto source = motor::shared( wire::output_slot< float_t >( 10.0f ) );
    auto * const output = source.mtr();
    if( !output || !inputs.connect( "scale", motor::move( source ) ) )
    {
        return fail( "Could not connect the scale source." );
    }

    // Connecting copies the value to the input slot immediately.
    if( input->get_value() != 10.0f || scale->get() != 1.0f )
    {
        return fail( "Connecting should update only the input slot." );
    }

    bridge.pull_data();
    if( scale->get() != 10.0f )
    {
        return fail( "The input bridge did not transfer the initial scale." );
    }

    input->get_value_and_reset();
    output->set_value( 20.0f );
    if( input->get_value() != 10.0f )
    {
        return fail( "The input changed before the source exchanged its value." );
    }

    output->exchange();
    if( input->get_value() != 20.0f || scale->get() != 10.0f )
    {
        return fail( "Exchanging should update only the input slot." );
    }

    bridge.pull_data();
    if( scale->get() != 20.0f )
    {
        return fail( "The input bridge did not transfer the updated scale." );
    }

    return true;
}

bool_t test_output_bridge( void_t )
{
    gfx::variable_set_t variables;
    auto * const scale = setup_variables( variables );
    if( !scale )
    {
        return fail( "Could not create the output bridge variables." );
    }

    gfx::wire_variable_output_bridge_t bridge( motor::shared( std::move( variables ) ) );
    auto & outputs = bridge.borrow_outputs();

    auto const * const output = outputs.borrow_by_cast< wire::output_slot< float_t > >( "scale" );
    auto const * const offset = outputs.borrow_by_cast< wire::output_slot< vec2f_t > >( "offset" );
    auto const * const rotation =
        outputs.borrow_by_cast< wire::output_slot< mat2f_t > >( "rotation" );

    if( !output || !offset || !rotation ||
        !initial_values( output->get_value(), offset->get_value(), rotation->get_value() ) )
    {
        return fail( "Unexpected output slot type or initial value." );
    }

    auto sink = motor::shared( wire::input_slot< float_t >( 0.0f ) );
    auto const * const input = sink.mtr();
    if( !input || !outputs.connect( "scale", motor::move( sink ) ) || input->get_value() != 1.0f )
    {
        return fail( "Connecting should copy the initial scale to the receiver." );
    }

    scale->set( 2.0f );
    if( output->get_value() != 1.0f || input->get_value() != 1.0f )
    {
        return fail( "Setting the variable changed a slot before pull_data." );
    }

    bridge.pull_data();
    if( output->get_value() != 2.0f || input->get_value() != 1.0f )
    {
        return fail( "Pulling should update only the output slot." );
    }

    bridge.exchange();
    if( input->get_value() != 2.0f )
    {
        return fail( "The receiver did not get the updated scale on exchange." );
    }

    return true;
}
} // namespace

int_t main( void_t )
{
    auto const initial = motor::memory::global_t::get_sib();

    bool_t const input_ok = test_input_bridge();
    bool_t const output_ok = test_output_bridge();

    if( motor::memory::global_t::get_sib() != initial )
    {
        std::fprintf( stderr, "The wire bridges left Motor memory allocated.\n" );
        motor::memory::global_t::dump_to_std();
        return 2;
    }

    return input_ok && output_ok ? 0 : 1;
}
