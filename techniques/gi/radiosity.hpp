// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "cornell.hpp"

#include <motor/math/utility/constants.hpp>
#include <algorithm>

namespace gi
{
class radiosity
{
    struct exchange
    {
        uint_t i, j;
        float_t to_i, to_j;
    };

    motor::vector< exchange > _pairs;

    // Keep the two buffers for the inner exchange loop across light updates.
    struct rgb
    {
        float_t r, g, b;
    };
    motor::vector< rgb > _outgoing, _incoming;

  public:

    // Visibility and form factors depend only on the static room.
    void_t prepare( scene const & world )
    {
        uint_t const count = uint_t( world.patches.size() );
        auto const * const patches = world.patches.data();
        _outgoing.resize( count );
        _incoming.resize( count );
        _pairs.clear();
        _pairs.reserve( size_t( count ) * count / 4 );

        colors endpoints( count );
        motor::vector< float_t > total( count, 0.0f );
        for( uint_t i = 0; i < count; ++i )
        {
            endpoints[ i ] = patches[ i ].p + patches[ i ].n * 0.001f;
        }

        float_t const pi = motor::math::constants< float_t >::pi();
        for( uint_t i = 0; i < count; ++i )
        {
            auto const & a = patches[ i ];
            if( !a.active ) continue;

            for( uint_t j = i + 1; j < count; ++j )
            {
                auto const & b = patches[ j ];
                if( !b.active || a.face == b.face ) continue;

                vec3_t const d = b.p - a.p;
                float_t const ca = a.n.dot( d );
                float_t const cb = -b.n.dot( d );
                if( ca <= 0.0f || cb <= 0.0f ) continue;
                if( !world.visible( endpoints[ i ], endpoints[ j ] ) ) continue;

                // The unnormalized cosines contribute one factor of distance squared.
                // A finite disk area bounds the near field symmetrically at corners.
                float_t const r2 = d.dot( d );
                float_t const kernel = ca * cb / ( r2 * ( pi * r2 + std::max( a.area, b.area ) ) );
                float_t const to_i = kernel * b.area;
                float_t const to_j = kernel * a.area;
                _pairs.push_back( { i, j, to_i, to_j } );
                total[ i ] += to_i;
                total[ j ] += to_j;
            }
        }

        // Bound each row sum by one without breaking area-weighted reciprocity
        // or redistributing light that escapes through the open front.
        for( auto & pair : _pairs )
        {
            float_t const scale = std::max( 1.0f, std::max( total[ pair.i ], total[ pair.j ] ) );
            pair.to_i /= scale;
            pair.to_j /= scale;
        }
    }

    void_t solve(
        scene const & world, colors const & direct, colors & indirect, uint_t const bounces )
    {
        size_t const count = world.patches.size();
        indirect.assign( count, vec3_t{} );
        if( !bounces || direct.size() != count || _outgoing.size() != count ) return;

        auto * const src = _outgoing.data();
        auto * const dst = _incoming.data();
        auto const * const pairs = _pairs.data();
        size_t const num_pairs = _pairs.size();

        // Each pass transports exactly one additional bounce. Apply the
        // receiver's diffuse reflectance only after gathering all senders.
        for( size_t i = 0; i < count; ++i )
        {
            src[ i ] = { direct[ i ].x(), direct[ i ].y(), direct[ i ].z() };
        }
        for( uint_t bounce = 0; bounce < bounces; ++bounce )
        {
            std::fill( _incoming.begin(), _incoming.end(), rgb{} );
            for( size_t k = 0; k < num_pairs; ++k )
            {
                auto const & p = pairs[ k ];
                dst[ p.i ].r += src[ p.j ].r * p.to_i;
                dst[ p.i ].g += src[ p.j ].g * p.to_i;
                dst[ p.i ].b += src[ p.j ].b * p.to_i;
                dst[ p.j ].r += src[ p.i ].r * p.to_j;
                dst[ p.j ].g += src[ p.i ].g * p.to_j;
                dst[ p.j ].b += src[ p.i ].b * p.to_j;
            }

            for( size_t i = 0; i < count; ++i )
            {
                vec3_t const incident( dst[ i ].r, dst[ i ].g, dst[ i ].b );
                vec3_t const reflected = incident * world.patches[ i ].albedo;
                indirect[ i ] += reflected;
                src[ i ] = { reflected.x(), reflected.y(), reflected.z() };
            }
        }
    }
};
} // namespace gi
