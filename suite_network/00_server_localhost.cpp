#include "localhost.hpp"

#include <motor/platform/network/network_module_creator.hpp>

namespace
{
using namespace motor::core::types;
namespace net = motor::network;

class server final : public net::iserver_handler
{
    loopback::exchange & _exchange;
    std::string_view _remaining = loopback::reply;
    bool_t _accepted = false;
    bool_t _greeted = false;

  public:

    explicit server( loopback::exchange & state ) noexcept : _exchange( state ) {}

    net::accept_result on_accept(
        net::client_id_t const, net::ipv4::address_cref_t address ) noexcept override
    {
        // This example serves exactly one loopback client.
        if( _accepted || !( address == net::ipv4::address_t( 127, 0, 0, 1 ) ) )
        {
            return net::accept_result::no_accept;
        }

        _accepted = true;
        return net::accept_result::ok;
    }

    net::transmit_result on_send(
        net::client_id_t const, byte_cptr_t & data, size_t & size ) noexcept override
    {
        data = nullptr;
        size = 0;

        if( !_greeted )
        {
            data = reinterpret_cast< byte_cptr_t >( loopback::greeting.data() );
            size = loopback::greeting.size();
            _greeted = true;
        }

        return net::transmit_result::ok;
    }

    net::receive_result on_receive(
        net::client_id_t const, byte_cptr_t const data, size_t const size ) noexcept override
    {
        if( !_greeted || !loopback::consume( _remaining, data, size ) )
        {
            _exchange.finish( loopback::result::unexpected_message );
        }
        else if( _remaining.empty() )
        {
            _exchange.finish( loopback::result::passed );
        }

        return net::receive_result::ok;
    }

    net::server_decision on_update( net::client_id_t const ) noexcept override
    {
        return _exchange.done() ? net::server_decision::shutdown_client
                                : net::server_decision::keep_going;
    }

    void_t on_close( net::client_id_t const ) noexcept override
    {
        _exchange.finish( loopback::result::disconnected );
    }
};
} // namespace

int_t main( void_t )
{
    motor::mtr_release_guard< net::imodule_t > module(
        motor::platform::network_module_creator::create() );

    if( !module.is_valid() ) return 1;

    static loopback::exchange state( std::chrono::seconds( 30 ) );
    auto const address = net::ipv4::binding_point_t::localhost_at( loopback::port );
    auto const id =
        module->create_tcp_server( { "localhost", address, motor::shared( server( state ) ) } );

    if( id == net::socket_id_t( -1 ) )
    {
        std::fputs( "Could not start the TCP server.\n", stderr );
        return 1;
    }

    return state.wait();
}
