#include <motor/core/id_registry.hpp>
#include <motor/log/global.h>

int main()
{
    motor::core::id_registry<0, 10, false> first;
    motor::core::id_registry<10, uint64_t( -1 ), false> second;
    auto const id = first.register_type( "myclass" );
    auto const repeated = first.register_type( "myclass" );
    auto const other = first.register_type( "myclass2" );
    auto const offset = second.register_type( "myclass" );

    using log = motor::log::global_t;
    bool ok = log::test( "Repeated names keep the same ID", repeated == id );
    ok = log::test( "Different names get different IDs", other != id ) && ok;
    ok = log::test( "The two ranges produce distinct IDs", offset != id ) && ok;
    ok = log::test( "The second range starts at 10", offset == 10 ) && ok;
    log::deinit();
    return ok ? 0 : 1;
}
