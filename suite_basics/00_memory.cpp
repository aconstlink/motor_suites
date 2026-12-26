#include <motor/memory/global.h>
#include <motor/std/string>
#include <motor/std/vector>

int main()
{
    auto const initial = motor::memory::global::get_sib();
    {
        // Exceed the inline string buffer to exercise the Motor allocator.
        motor::string_t message( 100, 'x' );
        motor::vector<motor::string_t> values( 2, message );
        values[0][0] = 'a';
        if( values[1] != message || values[0] == message ) return 1;
        if( motor::memory::global::get_sib() <= initial ) return 1;
    }
    return motor::memory::global::get_sib() == initial ? 0 : 1;
}
