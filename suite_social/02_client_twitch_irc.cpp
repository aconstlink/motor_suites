#include <motor/io/database.h>
#include <motor/platform/network/network_module_creator.hpp>
#include <motor/social/twitch/twitch_irc_client.h>

#include <atomic>
#include <cstdio>
#include <string_view>
#include <system_error>

namespace
{
using namespace motor::core::types;
namespace io = motor::io;
namespace net = motor::network;
namespace twitch = motor::social::twitch;

class chat_bot final : public twitch::twitch_irc_bot
{
    std::atomic< bool_t > const & _stop;

  public:

    chat_bot( io::database_mtr_safe_t database, io::location_in_t location,
        std::atomic< bool_t > const & stop ) noexcept
        : twitch_irc_bot( motor::move( database ), location ), _stop( stop )
    {
    }

    net::user_decision on_update( void_t ) noexcept override
    {
        if( _stop.load() ) return net::user_decision::shutdown;

        auto const decision = twitch_irc_bot::on_update();
        if( decision == net::user_decision::shutdown || _stop.load() )
        {
            return net::user_decision::shutdown;
        }

        commands_t commands;
        swap_commands( commands );

        for( auto const & command : commands )
        {
            if( command.name == "ping" )
            {
                send_response( "pong" );
            }
            else if( command.name == "commands" )
            {
                send_response( "!ping" );
            }
        }

        return net::user_decision::keep_going;
    }
};
} // namespace

int_t main( int_t const argc, char_t ** const argv )
{
    if( argc != 2 || std::string_view( argv[ 1 ] ) != "--live" )
    {
        std::puts( "Usage: 02_client_twitch_irc --live" );
        return 1;
    }

    io::path_t const root( DATAPATH );
    io::location_t const location( "twitch.pub.credentials" );
    std::error_code error;

    if( !motor::filesystem::is_regular_file( root / "working" / location.as_path(), error ) )
    {
        std::fputs( "Missing Twitch configuration in working/twitch/pub.credentials.\n", stderr );
        return 1;
    }

    motor::mtr_release_guard< net::imodule_t > module(
        motor::platform::network_module_creator::create() );

    if( !module.is_valid() ) return 1;

    static std::atomic< bool_t > stop = false;
    auto database = motor::shared( io::database_t( root, "working", "data" ) );
    auto bot = motor::shared( chat_bot( motor::move( database ), location, stop ) );

    auto const id = module->create_tcp_client(
        { "twitch", { "6667", "irc.chat.twitch.tv" }, motor::move( bot ) } );

    if( id == net::socket_id_t( -1 ) )
    {
        std::fputs( "Could not start the Twitch client.\n", stderr );
        return 1;
    }

    std::puts( "Live Twitch example. Press Enter to stop." );
    std::getchar();
    stop.store( true );

    return 0;
}
