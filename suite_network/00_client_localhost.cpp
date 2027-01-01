#include "localhost_client.hpp"

#include <motor/platform/network/network_module_creator.hpp>

using namespace motor::core::types;

int_t main( void_t )
{
    motor::mtr_release_guard< motor::network::imodule_t > module(
        motor::platform::network_module_creator::create() );

    if( !module.is_valid() ) return 1;

    static loopback::exchange state( std::chrono::seconds( 10 ) );

    auto const id = module->create_tcp_client(
        { "localhost", loopback::endpoint(), motor::shared( loopback::client( state ) ) } );

    if( id == motor::network::socket_id_t( -1 ) )
    {
        std::fputs( "Could not start the TCP client.\n", stderr );
        return 1;
    }

    return state.wait();
}
