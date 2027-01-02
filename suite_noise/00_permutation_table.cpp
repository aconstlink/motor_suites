#include "noise_test.hpp"

#include <motor/noise/permutation_table.h>

#include <array>

using namespace motor::core::types;

int_t main( void_t )
{
    motor::noise::permutation_table_t const single;
    if( single.get_num_entries() != 1 || single.get_upper_bound() != 0 ||
        single.permute_at( 0 ) != 0 || single.permute_at( 7, 13 ) != 0 ||
        single.permute_at( 7, 13, 23 ) != 0 )
    {
        return noise_test::fail( "The default permutation table must map every index to zero." );
    }

    constexpr uint_t seed = 127436;
    constexpr uint_t bits = 8;
    constexpr uint_t mixes = 3;
    constexpr uint_t count = 1u << bits;

    motor::noise::permutation_table_t const table( seed, bits, mixes );
    motor::noise::permutation_table_t const repeat( seed, bits, mixes );

    if( table.get_bit() != bits || table.get_num_entries() != count ||
        table.get_upper_bound() != count - 1 )
    {
        return noise_test::fail( "An 8-bit table must cover indices 0 through 255." );
    }

    // The shuffle sequence can differ between C runtimes.
    std::array< bool_t, count > seen{};
    for( uint_t i = 0; i < count; ++i )
    {
        auto const index = table.permute_at( i );
        if( index >= count || seen[ index ] )
        {
            return noise_test::fail( "Each index must occur exactly once." );
        }
        seen[ index ] = true;

        if( repeat.permute_at( i ) != index )
        {
            return noise_test::fail( "The same seed and settings must reproduce the permutation." );
        }

        if( table.permute_at( i + count ) != index )
        {
            return noise_test::fail( "1D lookups must wrap at the table size." );
        }
    }

    // With no shuffle each lookup adds its coordinates modulo the table size.
    motor::noise::permutation_table_t const identity( seed, bits, 0 );
    if( identity.permute_at( 250, 13 ) != 7 || identity.permute_at( 250, 13, 23 ) != 30 )
    {
        return noise_test::fail( "Unshuffled lookups must include every coordinate." );
    }

    auto const xy = table.permute_at( 7, 13 );
    if( table.permute_at( 7 + count, 13 ) != xy || table.permute_at( 7, 13 + count ) != xy )
    {
        return noise_test::fail( "2D lookups must wrap independently on both axes." );
    }

    auto const xyz = table.permute_at( 7, 13, 23 );
    if( table.permute_at( 7 + count, 13, 23 ) != xyz ||
        table.permute_at( 7, 13 + count, 23 ) != xyz ||
        table.permute_at( 7, 13, 23 + count ) != xyz )
    {
        return noise_test::fail( "3D lookups must wrap independently on all three axes." );
    }

    return 0;
}
