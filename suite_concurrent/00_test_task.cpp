#include <motor/concurrent/task/task.hpp>
#include <motor/memory/global.h>

using namespace motor::core::types;

int_t main( void_t )
{
    using task = motor::concurrent::task_t;
    auto const initial = motor::memory::global::get_sib();
    auto instance = motor::shared( task( []( task::task_funk_param_in_t ) {} ) );
    motor::release( motor::move( instance ) );
    return motor::memory::global::get_sib() == initial ? 0 : 1;
}
