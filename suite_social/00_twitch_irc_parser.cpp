#include <motor/social/twitch/irc_parser.hpp>

#include <cstdio>

using namespace motor::core::types;

namespace
{
namespace twitch = motor::social::twitch;
using twitch::irc_command;

struct expected_command
{
    irc_command command;
    motor::string_t parameter;
    twitch::tags_t tags;
};

bool_t check_messages( twitch::irc_parser const & parser, char_t const * const name,
    size_t const expected_lines, motor::vector< expected_command > const & expected )
{
    size_t lines = 0;
    parser.for_each( [ &lines ]( auto const & ) { ++lines; } );

    if( lines != expected_lines )
    {
        std::fprintf( stderr, "Unexpected line count for %s (expected %zu, got %zu).\n", name,
            expected_lines, lines );
        return false;
    }

    size_t count = 0;
    bool_t valid = true;

    parser.for_each(
        [ & ]( irc_command const command, twitch::tags_cref_t tags, motor::string_in_t parameter )
    {
        size_t const index = count++;
        if( index >= expected.size() ) return true;

        auto const & message = expected[ index ];
        if( command != message.command || parameter != message.parameter )
        {
            std::fprintf( stderr, "%s expected %s '%s', got %s '%s'.\n", name,
                twitch::to_string( message.command ).c_str(), message.parameter.c_str(),
                twitch::to_string( command ).c_str(), parameter.c_str() );
            valid = false;
        }

        if( tags != message.tags )
        {
            std::fprintf( stderr, "%s got unexpected tags for command %zu.\n", name, index + 1 );
            valid = false;
        }

        return true;
    } );

    if( count != expected.size() )
    {
        std::fprintf( stderr, "Unexpected command count for %s (expected %zu, got %zu).\n", name,
            expected.size(), count );
        return false;
    }

    return valid;
}
} // namespace

int_t main( void_t )
{
    twitch::irc_parser parser;
    bool_t passed = true;

    auto const check = [ & ]( char_t const * const name, motor::string_in_t input,
                           size_t const lines, motor::vector< expected_command > const & expected )
    {
        parser.clear();

        if( !parser.parse( input ) )
        {
            std::fprintf( stderr, "%s could not be parsed.\n", name );
            passed = false;
        }
        else if( !check_messages( parser, name, lines, expected ) )
        {
            passed = false;
        }
    };

    check( "PING", "PING :tmi.twitch.tv\r\n", 1, { { irc_command::ping, "tmi.twitch.tv", {} } } );

    check( "JOIN", ":alice!alice@alice.tmi.twitch.tv JOIN #demo\r\n", 1,
        { { irc_command::join, "#demo", { { "display-name", "alice" } } } } );

    check( "PRIVMSG",
        "@display-name=Alice;user-id=42 :alice!alice@alice.tmi.twitch.tv "
        "PRIVMSG #demo :Hello chat!",
        1,
        { { irc_command::privmsg, "Hello chat!",
            { { "display-name", "Alice" }, { "user-id", "42" } } } } );

    check( "PRIVMSG with semicolon",
        "@display-name=Alice :alice!alice@alice.tmi.twitch.tv PRIVMSG #demo :Hello; world\r\n", 1,
        { { irc_command::privmsg, "Hello; world", { { "display-name", "Alice" } } } } );

    check( "Mixed messages",
        "PING :tmi.twitch.tv\r\n"
        ":tmi.twitch.tv UNKNOWN #demo :Ignore me\r\n"
        "@msg-id=unrecognized_cmd :tmi.twitch.tv NOTICE #demo :Unrecognized command: /color\r\n",
        3,
        { { irc_command::ping, "tmi.twitch.tv", {} },
            { irc_command::notice, "Unrecognized command: /color",
                { { "msg-id", "unrecognized_cmd" } } } } );

    parser.clear();
    if( !check_messages( parser, "clear()", 0, {} ) ) passed = false;

    return passed ? 0 : 1;
}
