#include <motor/concurrent/parallel_for.hpp>
#include <motor/memory/global.h>
#include <motor/log/global.h>
#include <atomic>
#include <motor/std/vector>

using namespace motor::core::types;

int_t main( void_t )
{
    using range = motor::concurrent::range_1d< size_t >;
    auto const initial = motor::memory::global::get_sib();
    bool_t const ok = []
    {
        // Both dimensions must reach the parallel path.
        constexpr size_t rows = 128;
        constexpr size_t columns = 256;
        motor::vector< std::atomic< uint_t > > visits( rows * columns );
        std::atomic< bool_t > valid{ true };

        motor::concurrent::parallel_for< size_t >( range( rows ), [ & ]( range const & outer )
        {
            if( outer.end() > rows || outer.begin() > outer.end() )
            {
                valid = false;
                return;
            }
            for( size_t row = outer.begin(); row < outer.end(); ++row )
            {
                motor::concurrent::parallel_for< size_t >( range( columns ),
                    [ &, row ]( range const & inner )
                {
                    if( inner.end() > columns || inner.begin() > inner.end() )
                    {
                        valid = false;
                        return;
                    }
                    for( size_t col = inner.begin(); col < inner.end(); ++col )
                        ++visits[ row * columns + col ];
                } );
            }
        } );
        for( auto const & hits : visits )
            if( hits != 1 ) return false;
        return valid.load();
    }();

    motor::concurrent::global::deinit();
    motor::log::global::deinit();
    if( motor::memory::global::get_sib() != initial )
    {
        motor::memory::global::dump_to_std();
        return 2;
    }
    return ok ? 0 : 1;
}
