#include <motor/application/window/window.h>
#include <motor/memory/global.h>

int main()
{
    auto const initial = motor::memory::global::get_sib();

    motor::application::window_mtr_t win =
        motor::shared( motor::application::window_t(), "[test] : window" );
    motor::release( motor::move( win ) );

    motor::memory::global::dump_to_std();
    return motor::memory::global::get_sib() == initial ? 0 : 1;
}
