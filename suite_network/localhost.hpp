#pragma once

#include <motor/network/imodule.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <string_view>
#include <thread>

namespace loopback
{
using namespace motor::core::types;
namespace net = motor::network;

inline constexpr uint_t port = 3456;
inline constexpr std::string_view greeting = "Hello Client";
inline constexpr std::string_view reply = "ok";

// A TCP receive callback may contain only part of the expected message.
inline bool_t consume( std::string_view & remaining, byte_cptr_t const bytes, size_t const size )
{
    std::string_view const chunk( reinterpret_cast< char_cptr_t >( bytes ), size );

    if( !remaining.starts_with( chunk ) )
    {
        return false;
    }

    remaining.remove_prefix( size );
    return true;
}

enum class result
{
    pending,
    passed,
    connection_failed,
    unexpected_message,
    send_failed,
    disconnected,
    timed_out
};

// The network worker reports its result to main or the application update thread.
class exchange
{
    using clock = std::chrono::steady_clock;

    std::atomic< result > _result{ result::pending };
    clock::time_point const _deadline;

  public:

    explicit exchange( std::chrono::seconds const timeout ) : _deadline( clock::now() + timeout ) {}

    void_t finish( result const value ) noexcept
    {
        // A later close notification must not replace the first result.
        auto const outcome = clock::now() >= _deadline ? result::timed_out : value;
        auto expected = result::pending;
        _result.compare_exchange_strong( expected, outcome );
    }

    bool_t done( void_t ) noexcept
    {
        if( clock::now() >= _deadline )
        {
            finish( result::timed_out );
        }

        return _result.load() != result::pending;
    }

    int_t report( void_t ) const noexcept
    {
        switch( _result.load() )
        {
        case result::passed:
            std::puts( "Local TCP handshake passed." );
            return 0;
        case result::connection_failed:
            std::fputs( "Could not connect to the local server.\n", stderr );
            break;
        case result::unexpected_message:
            std::fputs( "Unexpected TCP handshake data.\n", stderr );
            break;
        case result::send_failed:
            std::fputs( "Could not send the acknowledgement.\n", stderr );
            break;
        case result::disconnected:
            std::fputs( "Connection closed before the handshake completed.\n", stderr );
            break;
        case result::timed_out:
            std::fputs( "Local TCP handshake timed out.\n", stderr );
            break;
        case result::pending:
            std::fputs( "Local TCP handshake did not finish.\n", stderr );
            break;
        }

        return 1;
    }

    int_t wait( void_t ) noexcept
    {
        while( !done() )
        {
            std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
        }

        return report();
    }
};
} // namespace loopback
