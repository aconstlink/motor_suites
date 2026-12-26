#include <motor/memory/global.h>
#include <motor/std/vector>
#include <motor/std/vector_pod>
#include <utility>

int main()
{
    auto const initial = motor::memory::global::get_sib();
    {
        struct entry { void * ptr; };
        motor::vector_pod<entry> entries( 100 );
        if( entries.size() != 100 ) return 1;
        for( size_t i = 0; i < entries.size(); ++i )
            entries[i].ptr = motor::memory::global::alloc( 10 );
        for( size_t i = 0; i < entries.size(); ++i )
            motor::memory::global::dealloc( entries[i].ptr );
    }
    {
        motor::vector_pod<size_t> values{ 1, 2, 3, 4, 5, 6, 7, 8 };
        values.erase( 5 );
        size_t const expected[] = { 1, 2, 3, 4, 6, 7, 8 };
        if( values.size() != 7 ) return 1;
        for( size_t i = 0; i < values.size(); ++i )
            if( values[i] != expected[i] ) return 1;

        auto moved = std::move( values );
        if( values.size() != 0 || moved.size() != 7 || moved[4] != 6 ) return 1;
    }
    {
        motor::vector<motor::vector_pod<size_t>> nested( 8 );
        nested[0].reserve( 10 );
        if( nested[0].capacity() < 10 || nested[0].size() != 0 || nested[1].size() != 0 ) return 1;
    }
    return motor::memory::global::get_sib() == initial ? 0 : 1;
}
