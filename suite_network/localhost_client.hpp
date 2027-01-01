#pragma once

#include "localhost.hpp"

namespace loopback
{
inline net::ipv4::binding_point_host_t endpoint( void_t )
{
    return { motor::to_string( port ), "127.0.0.1" };
}

class client final : public net::iclient_handler
{
    exchange & _exchange;
    std::string_view _remaining = greeting;
    bool_t _sending = false;
    bool_t _sent = false;

  public:

    explicit client( exchange & state ) noexcept : _exchange( state ) {}

    net::user_decision on_connect(
        net::connect_result const connection, size_t const ) noexcept override
    {
        if( connection == net::connect_result::closed )
        {
            _exchange.finish( _sent ? result::passed : result::disconnected );
        }
        else if( connection != net::connect_result::established )
        {
            _exchange.finish( result::connection_failed );
        }

        return net::user_decision::keep_going;
    }

    net::user_decision on_update( void_t ) noexcept override
    {
        return _exchange.done() ? net::user_decision::shutdown : net::user_decision::keep_going;
    }

    net::user_decision on_sync( void_t ) noexcept override
    {
        return on_update();
    }

    void_t on_receive( byte_cptr_t const data, size_t const size ) noexcept override
    {
        if( !consume( _remaining, data, size ) )
        {
            _exchange.finish( result::unexpected_message );
        }
    }

    void_t on_received( void_t ) noexcept override {}

    void_t on_send( byte_cptr_t & data, size_t & size ) noexcept override
    {
        data = nullptr;
        size = 0;

        if( !_remaining.empty() || _sending || _sent || _exchange.done() )
        {
            return;
        }

        data = reinterpret_cast< byte_cptr_t >( reply.data() );
        size = reply.size();
        _sending = true;
    }

    void_t on_sent( net::transmit_result const status ) noexcept override
    {
        // Motor also calls on_sent on iterations where no bytes were submitted.
        if( !_sending ) return;

        _sending = false;
        _sent = status == net::transmit_result::ok;

        if( !_sent )
        {
            _exchange.finish( result::send_failed );
        }
    }
};
} // namespace loopback
