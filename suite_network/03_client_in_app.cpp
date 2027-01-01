#include "localhost_client.hpp"

#include <motor/platform/global.h>

namespace
{
using namespace motor::core::types;

class client_app final : public motor::application::app
{
    loopback::exchange & _exchange;

  public:

    explicit client_app( loopback::exchange & state ) noexcept : _exchange( state ) {}

    void_t on_init( void_t ) noexcept override
    {
        create_tcp_client(
            "app_client", loopback::endpoint(), motor::shared( loopback::client( _exchange ) ) );
    }

    void_t on_update( motor::application::app::update_data_in_t ) noexcept override
    {
        if( _exchange.done() )
        {
            close();
        }
    }
};
} // namespace

int_t main( void_t )
{
    static loopback::exchange state( std::chrono::seconds( 10 ) );
    auto carrier =
        motor::platform::global_t::create_carrier( motor::shared( client_app( state ) ) );

    if( carrier == nullptr ) return 1;

    auto const code = carrier->exec();
    motor::release( carrier );

    return code == 0 ? state.report() : code;
}
