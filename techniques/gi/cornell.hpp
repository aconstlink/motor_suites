// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include <motor/math/vector/vector3.hpp>
#include <motor/math/vector/vector4.hpp>
#include <motor/math/utility/angle.hpp>
#include <motor/std/vector>

#include <algorithm>
#include <cmath>

namespace gi
{
using namespace motor::core::types;
using vec3_t = motor::math::vec3f_t;
using vec4_t = motor::math::vec4f_t;
using colors = motor::vector< vec3_t >;

constexpr float_t half_room = 2.75f;

struct lamp
{
    float_t x = 0.0f;
    float_t z = 0.55f;
    float_t size = 1.8f;
    float_t intensity = 165.0f;

    bool_t operator==( lamp const & ) const noexcept = default;
};

struct patch
{
    vec3_t p, n, albedo;
    float_t area;
    size_t face;
    bool_t active;
};

struct surface
{
    vec3_t center, u, v, n, albedo;
    size_t first, cols, rows;
};

struct block
{
    vec4_t frame;  // XZ center and local X axis.
    vec3_t bounds; // Half width, full height and half depth.

    block( float_t const x, float_t const z, float_t const degrees, float_t const h ) noexcept
        : frame( x, z, std::cos( motor::math::angle< float_t >::degree_to_radian( degrees ) ),
              std::sin( motor::math::angle< float_t >::degree_to_radian( degrees ) ) ),
          bounds( 0.825f, h, 0.825f )
    {
    }

    // Test a finite segment in the local coordinates of this upright box.
    bool_t intersects( vec3_t const & a, vec3_t const & b ) const noexcept
    {
        if( a.y() > bounds.y() && b.y() > bounds.y() ) return false;
        float_t enter = 0.0f;
        float_t leave = 1.0f;
        auto const slab = [ & ](
                              float_t const p, float_t const d, float_t const lo, float_t const hi )
        {
            if( std::abs( d ) < 1.e-6f ) return p >= lo && p <= hi;
            float_t const t0 = ( lo - p ) / d;
            float_t const t1 = ( hi - p ) / d;
            enter = std::max( enter, std::min( t0, t1 ) );
            leave = std::min( leave, std::max( t0, t1 ) );
            return enter < leave;
        };

        float_t const x = a.x() - frame.x();
        float_t const z = a.z() - frame.y();
        float_t const dx = b.x() - a.x();
        float_t const dz = b.z() - a.z();
        float_t const c = frame.z();
        float_t const s = frame.w();
        return slab( x * c + z * s, dx * c + dz * s, -bounds.x(), bounds.x() ) &&
               slab( z * c - x * s, dz * c - dx * s, -bounds.z(), bounds.z() ) &&
               slab( a.y(), b.y() - a.y(), 0.0f, bounds.y() );
    }
};

struct scene
{
    block const short_box{ -1.48f, 0.68f, 28.0f, 1.65f };
    block const tall_box{ 1.46f, -0.76f, -26.0f, 3.3f };
    motor::vector< surface > faces;
    motor::vector< patch > patches;
    size_t first_wall = 0;

    scene()
    {
        vec3_t const white( 0.78f, 0.78f, 0.78f );
        vec3_t const x( half_room, 0, 0 );
        vec3_t const y( 0, half_room, 0 );
        vec3_t const z( 0, 0, half_room );

        face( { 0, 0, 0 }, z, x, white );
        face( y + y, x, z, white );
        face( y - z, x, y, white );

        auto const add_box = [ & ]( block const & b )
        {
            auto const & f = b.frame;
            vec3_t const u = vec3_t( f.z(), 0, f.w() ) * b.bounds.x();
            vec3_t const v = vec3_t( -f.w(), 0, f.z() ) * b.bounds.z();
            vec3_t const h( 0, b.bounds.y() * 0.5f, 0 );
            vec3_t const center( f.x(), h.y(), f.y() );
            face( center + h, v, u, white );
            face( center + u, h, v, white );
            face( center - u, v, h, white );
            face( center + v, u, h, white );
            face( center - v, h, u, white );
        };
        add_box( short_box );
        add_box( tall_box );

        // Draw the side walls last so they can be hidden without changing transport.
        first_wall = patches.size();
        face( y - x, y, z, { 0.86f, 0.025f, 0.015f } );
        face( y + x, z, y, { 0.02f, 0.75f, 0.04f } );
    }

    bool_t visible( vec3_t const & a, vec3_t const & b ) const noexcept
    {
        return !short_box.intersects( a, b ) && !tall_box.intersects( a, b );
    }

  private:

    void_t face( vec3_t const & center, vec3_t const & u, vec3_t const & v, vec3_t const & albedo )
    {
        auto const count = []( vec3_t const & axis )
        {
            return size_t( std::ceil( 2.0f * axis.length() / 0.33f ) );
        };
        size_t const cols = count( u );
        size_t const rows = count( v );
        size_t const id = faces.size();
        vec3_t const n = u.crossed( v ).normalized();
        float_t const area = 4.0f * u.length() * v.length() / float_t( cols * rows );
        faces.push_back( { center, u, v, n, albedo, patches.size(), cols, rows } );
        for( size_t j = 0; j < rows; ++j )
        {
            for( size_t i = 0; i < cols; ++i )
            {
                vec3_t const p = center +
                                 u * ( ( 2.0f * float_t( i ) + 1.0f ) / float_t( cols ) - 1.0f ) +
                                 v * ( ( 2.0f * float_t( j ) + 1.0f ) / float_t( rows ) - 1.0f );
                // Exclude the hidden parts of the floor from both solvers.
                bool_t const active = p.y() > 0.0f || visible( p, p );
                patches.push_back( { p, n, albedo, area, id, active } );
            }
        }
    }
};

// Outgoing diffuse radiance from the area light, shared by both methods.
// The luminous ceiling rectangle itself is drawn separately and never reinjected.
inline void_t illuminate( scene const & world, lamp const & light, colors & direct )
{
    constexpr uint_t samples = 32;
    vec3_t points[ samples ];
    float_t v = 0.5f;
    for( uint_t i = 0; i < samples; ++i )
    {
        float_t const u = ( float_t( i ) + 0.5f ) / float_t( samples );
        points[ i ] = { light.x + light.size * ( u - 0.5f ), 2.0f * half_room,
            light.z + light.size * ( v - 0.5f ) };
        v = std::fmod( v + 0.61803399f, 1.0f );
    }

    float_t const scale =
        light.intensity * light.size * light.size / ( float_t( samples ) * 3.14159265f );
    direct.resize( world.patches.size() );
    for( size_t i = 0; i < world.patches.size(); ++i )
    {
        auto const & s = world.patches[ i ];
        float_t sum = 0.0f;
        if( s.active && s.n.y() > -0.99f && scale > 0.0f )
        {
            vec3_t const origin = s.p + s.n * 0.001f;
            for( auto const & point : points )
            {
                vec3_t const ray = point - origin;
                float_t const cosine = s.n.dot( ray );
                if( cosine <= 0.0f || !world.visible( origin, point ) ) continue;
                float_t const r2 = ray.dot( ray );
                sum += cosine * ray.y() / ( r2 * r2 );
            }
        }
        direct[ i ] = s.albedo * ( sum * scale );
    }
}
} // namespace gi
