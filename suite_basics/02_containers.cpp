#include <motor/memory/global.h>
#include <motor/std/string>
#include <motor/std/vector>

int main()
{
    auto const initial = motor::memory::global::get_sib();
    {
        using strings = motor::vector<motor::string_t>;
        strings values( strings::allocator_type( "container reallocation" ) );
        values.emplace_back( "Hello World" );
        for( auto capacity : { 1000u, 2000u, 5000u } )
        {
            values.reserve( capacity );
            if( values.capacity() < capacity || values.size() != 1 || values[0] != "Hello World" )
                return 1;
        }
    }
    return motor::memory::global::get_sib() == initial ? 0 : 1;
}
