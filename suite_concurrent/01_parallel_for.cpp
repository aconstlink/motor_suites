#include <motor/concurrent/parallel_for.hpp>
#include <motor/memory/global.h>
#include <motor/log/global.h>
#include <atomic>
#include <cstdio>
#include <motor/std/vector>

using namespace motor::core::types;

namespace
{
bool_t check_range( size_t const begin, size_t const count )
{
    using range = motor::concurrent::range_1d< size_t >;
    motor::vector< std::atomic< uint_t > > visits( count );
    std::atomic< bool_t > valid{ true };
    motor::concurrent::parallel_for< size_t >( range( begin, begin + count ),
        [ & ]( range const & part )
    {
        if( part.begin() < begin || part.end() > begin + count || part.begin() > part.end() )
        {
            valid = false;
            return;
        }
        for( size_t i = part.begin(); i < part.end(); ++i ) ++visits[ i - begin ];
    } );

    if( !valid ) return false;
    for( auto const & hits : visits )
        if( hits != 1 ) return false;
    return true;
}
} // namespace

int_t main( void_t )
{
    auto const initial = motor::memory::global::get_sib();
    bool_t ok = true;
    // Exercise both sides of the serial cutoff, a remainder and repeated pool use.
    for( size_t const count : { 0u, 1u, 99u, 100u, 100003u, 100000u, 100000u } )
    {
        if( !check_range( 7, count ) )
        {
            std::fprintf( stderr, "Invalid partition for %zu elements\n", count );
            ok = false;
        }
    }
    motor::concurrent::global::deinit();
    motor::log::global::deinit();
    if( motor::memory::global::get_sib() != initial )
    {
        motor::memory::global::dump_to_std();
        return 2;
    }
    return ok ? 0 : 1;
}
