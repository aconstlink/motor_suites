#include <motor/memory/global.h>

namespace
{
    struct object
    {
        int value = 0;
    };
    motor_typedef( object );

    // A borrowed pointer does not transfer a reference.
    object_mtr_t increment( object_mtr_t ptr )
    {
        ++ptr->value;
        return ptr;
    }

    // Consume a shared or unique reference.
    object_mtr_t increment( object_mtr_safe_t ptr )
    {
        ++ptr->value;
        return motor::release( motor::move( ptr ) );
    }
}

int main()
{
    auto const initial = motor::memory::global::get_sib();
    object_mtr_t data = motor::shared( object(), "ownership example" );

    auto * borrowed = increment( data );
    bool ok = borrowed == data && data->value == 1;
    auto * shared = increment( motor::share( data ) );
    ok = ok && shared == data && data->value == 2;
    auto * remaining = increment( motor::unique( data ) );
    ok = ok && !data && !remaining;

    return ok && motor::memory::global::get_sib() == initial ? 0 : 1;
}
