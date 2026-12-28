// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "cornell.hpp"

#include <algorithm>
#include <cmath>

namespace gi
{
// The room geometry is static. Cache opacity, mip weights and cone footprints,
// then inject the current direct radiance whenever the panel moves.
class voxel_cones
{
    static constexpr uint_t resolution = 32;
    static constexpr uint_t levels = 4;
    static constexpr float_t scale = float_t( resolution - 1 ) / ( 2.0f * half_room );

    struct level
    {
        uint_t side, offset;

        uint_t index( uint_t const x, uint_t const y, uint_t const z ) const noexcept
        {
            return offset + x + side * ( y + side * z );
        }
    };

    struct cell
    {
        vec3_t normal;
        float_t opacity = 0.0f;
    };

    struct tap
    {
        uint_t target, source;
        float_t weight;
    };

    level _grid[ levels ]{};
    motor::vector< cell > _cells;
    motor::vector< tap > _injection;
    motor::vector< tap > _mips;
    motor::vector< tap > _transport;
    colors _radiance;
    float_t _cached_angle = 0.0f;

    static vec3_t grid_position( vec3_t const & p ) noexcept
    {
        // The centers of the outer voxels coincide with the room walls.
        return ( p + vec3_t( half_room, 0, half_room ) ) * scale + 0.5f;
    }

    void_t voxelize( scene const & world )
    {
        // Rasterize each patch over its entire footprint at half-voxel spacing.
        // At a shared voxel choose the patch nearest to the voxel center.
        motor::vector< uint_t > owners( resolution * resolution * resolution );
        for( uint_t i = 0; i < world.patches.size(); ++i )
        {
            auto const & p = world.patches[ i ];
            if( !p.active ) continue;

            auto const & face = world.faces[ p.face ];
            vec3_t const u = face.u / float_t( face.cols );
            vec3_t const v = face.v / float_t( face.rows );
            uint_t const cols = uint_t( std::ceil( u.length() * scale * 4.0f ) );
            uint_t const rows = uint_t( std::ceil( v.length() * scale * 4.0f ) );
            for( uint_t y = 0; y < rows; ++y )
            {
                for( uint_t x = 0; x < cols; ++x )
                {
                    vec3_t const q =
                        grid_position( p.p + u * ( ( 2 * x + 1 ) / float_t( cols ) - 1 ) +
                                       v * ( ( 2 * y + 1 ) / float_t( rows ) - 1 ) );
                    uint_t const id =
                        _grid[ 0 ].index( uint_t( q.x() ), uint_t( q.y() ), uint_t( q.z() ) );
                    auto & voxel = _cells[ id ];
                    if( voxel.opacity > 0.0f )
                    {
                        vec3_t const center( std::floor( q.x() ) + 0.5f, std::floor( q.y() ) + 0.5f,
                            std::floor( q.z() ) + 0.5f );
                        auto const & other = world.patches[ owners[ id ] ];
                        if( ( grid_position( other.p ) - center ).length2() <=
                            ( grid_position( p.p ) - center ).length2() )
                            continue;
                    }
                    owners[ id ] = i;
                    voxel = { p.n, 1.0f };
                }
            }
        }

        for( uint_t i = 0; i < owners.size(); ++i )
        {
            if( _cells[ i ].opacity > 0.0f ) _injection.push_back( { i, owners[ i ], 1.0f } );
        }
    }

    void_t build_level( level const & fine, level const & coarse )
    {
        size_t const start = _mips.size();
        uint_t const count = fine.side * fine.side * fine.side;
        for( uint_t i = 0; i < count; ++i )
        {
            uint_t const src = fine.offset + i;
            auto const & child = _cells[ src ];
            if( child.opacity == 0.0f ) continue;

            uint_t const row = i / fine.side;
            uint_t const dst = coarse.index(
                ( i % fine.side ) / 2, ( row % fine.side ) / 2, ( row / fine.side ) / 2 );
            auto & parent = _cells[ dst ];
            parent.opacity += child.opacity;
            parent.normal += child.normal * child.opacity;
            _mips.push_back( { dst, src, child.opacity } );
        }

        for( size_t i = start; i < _mips.size(); ++i )
        {
            auto & link = _mips[ i ];
            link.weight /= _cells[ link.target ].opacity;
        }
        // A one-voxel sheet covers a whole parent footprint with four
        // children. Averaging over volume would erase walls at larger LODs.
        for( uint_t i = 0; i < count / 8; ++i )
        {
            auto & c = _cells[ coarse.offset + i ];
            if( c.opacity == 0.0f ) continue;
            c.normal /= c.opacity;
            c.opacity = std::min( 1.0f, c.opacity * 0.25f );
        }
    }

    // Sample one level trilinearly. Opacity blocks light from either side,
    // while radiance is contributed only by surfaces facing the receiver.
    float_t sample( level const & grid, vec3_t const & q, vec3_t const & direction,
        uint_t const receiver, float_t const weight )
    {
        vec3_t const p = q * ( float_t( grid.side ) / resolution ) - 0.5f;
        auto const axis = [ & ]( float_t const coordinate )
        {
            return uint_t( std::clamp( coordinate, 0.0f, float_t( grid.side - 2 ) ) );
        };
        uint_t const x = axis( p.x() ), y = axis( p.y() ), z = axis( p.z() );
        float_t const u = std::clamp( p.x() - x, 0.0f, 1.0f );
        float_t const v = std::clamp( p.y() - y, 0.0f, 1.0f );
        float_t const w = std::clamp( p.z() - z, 0.0f, 1.0f );

        float_t alpha = 0.0f;
        for( uint_t k = 0; k < 8; ++k )
        {
            uint_t const dx = k & 1, dy = ( k >> 1 ) & 1, dz = k >> 2;
            uint_t const id = grid.index( x + dx, y + dy, z + dz );
            auto const & voxel = _cells[ id ];
            if( voxel.opacity == 0.0f ) continue;

            float_t const coverage =
                voxel.opacity * ( dx ? u : 1 - u ) * ( dy ? v : 1 - v ) * ( dz ? w : 1 - w );
            alpha += coverage;
            float_t const facing = std::clamp( -4.0f * direction.dot( voxel.normal ), 0.0f, 1.0f );
            float_t const contribution = weight * coverage * facing;
            if( contribution > 0.00001f ) _transport.push_back( { receiver, id, contribution } );
        }
        return alpha;
    }

    void_t trace( uint_t const receiver, vec3_t const & origin, vec3_t const & direction,
        float_t const slope, float_t weight )
    {
        float_t t = 0.75f;
        while( weight > 0.001f )
        {
            vec3_t const q = origin + direction * t;
            if( q.x() < 0 || q.x() > resolution || q.y() < 0 || q.y() > resolution || q.z() < 0 ||
                q.z() > resolution )
                break;

            float_t const diameter = std::clamp( slope * t, 1.0f, float_t( 1 << ( levels - 1 ) ) );
            float_t const lod = std::clamp( std::log2( diameter ), 0.0f, float_t( levels - 1 ) );
            uint_t const lo = uint_t( lod );
            float_t const blend = lod - lo;
            float_t alpha = sample( _grid[ lo ], q, direction, receiver, weight * ( 1 - blend ) ) *
                            ( 1 - blend );
            if( lo + 1 < levels && blend > 0.0f )
            {
                alpha += sample( _grid[ lo + 1 ], q, direction, receiver, weight * blend ) * blend;
            }
            weight *= 1.0f - alpha;
            t += diameter * 0.55f;
        }
    }

    void_t build_cones( scene const & world )
    {
        _transport.clear();
        _cached_angle = aperture;
        using angle_t = motor::math::angle< float_t >;
        float_t const slope = 2.0f * std::tan( angle_t::degree_to_radian( _cached_angle * 0.5f ) );
        for( uint_t i = 0; i < world.patches.size(); ++i )
        {
            auto const & p = world.patches[ i ];
            if( !p.active ) continue;

            // Lift the cone origins out of the voxelized receiver. The central
            // cone and the ring share unit weight for a diffuse hemisphere.
            vec3_t const origin = grid_position( p.p ) + p.n * 0.9f;
            auto const & face = world.faces[ p.face ];
            vec3_t const u = face.u.normalized();
            vec3_t const v = face.v.normalized();
            trace( i, origin, p.n, slope, 0.2f );
            for( uint_t k = 0; k < 8; ++k )
            {
                float_t const angle = angle_t::degree_to_radian( float_t( k ) * 45.0f );
                vec3_t const tangent = u * std::cos( angle ) + v * std::sin( angle );
                trace( i, origin, p.n * 0.6f + tangent * 0.8f, slope, 0.1f );
            }
        }
    }

    static void_t accumulate(
        motor::vector< tap > const & taps, colors const & source, colors & target )
    {
        auto const * const src = source.data();
        auto * const dst = target.data();
        auto const * const links = taps.data();
        size_t const count = taps.size();
        for( size_t i = 0; i < count; ++i )
        {
            auto const & t = links[ i ];
            dst[ t.target ] += src[ t.source ] * t.weight;
        }
    }

  public:

    float_t aperture = 45.0f; // Full angle in degrees.

    void_t prepare( scene const & world )
    {
        uint_t count = 0;
        uint_t side = resolution;
        for( auto & grid : _grid )
        {
            grid = { side, count };
            count += side * side * side;
            side /= 2;
        }
        _cells.assign( count, cell{} );
        _radiance.resize( count );
        _injection.clear();
        _mips.clear();
        voxelize( world );

        for( uint_t l = 1; l < levels; ++l )
        {
            build_level( _grid[ l - 1 ], _grid[ l ] );
        }
        _cached_angle = 0.0f;
    }

    void_t solve( scene const & world, colors const & direct, colors & indirect )
    {
        indirect.assign( world.patches.size(), vec3_t{} );
        if( direct.size() != world.patches.size() || _cells.empty() ) return;
        aperture = std::clamp( aperture, 20.0f, 70.0f );
        if( aperture != _cached_angle ) build_cones( world );

        std::fill( _radiance.begin(), _radiance.end(), vec3_t{} );
        accumulate( _injection, direct, _radiance );
        // Mip links are ordered from fine to coarse, so one buffer suffices.
        accumulate( _mips, _radiance, _radiance );
        accumulate( _transport, _radiance, indirect );
        for( size_t i = 0; i < indirect.size(); ++i ) indirect[ i ] *= world.patches[ i ].albedo;
    }
};
} // namespace gi
