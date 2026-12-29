#pragma once

#include <motor/graphics/object/geometry_object.h>
#include <motor/graphics/object/image_object.h>

namespace shader_quad
{
using namespace motor::core::types;

inline motor::graphics::geometry_object_t make_quad( float_t const half_extent )
{
    namespace gfx = motor::graphics;
    using point_t = motor::math::vec3f_t;
    using uv_t = motor::math::vec2f_t;

    struct vertex
    {
        point_t position;
        uv_t uv;
    };

    gfx::vertex_buffer_t vertices;
    vertices.add_layout_element(
        gfx::vertex_attribute::position, gfx::type::tfloat, gfx::type_struct::vec3 );
    vertices.add_layout_element(
        gfx::vertex_attribute::texcoord0, gfx::type::tfloat, gfx::type_struct::vec2 );

    vertices.resize( 6 ).update< vertex >( [ half_extent ]( vertex * const data, size_t const )
    {
        float_t const h = half_extent;

        data[ 0 ] = { point_t( -h, -h, 0.0f ), uv_t( 0.0f, 0.0f ) };
        data[ 1 ] = { point_t( -h, h, 0.0f ), uv_t( 0.0f, 1.0f ) };
        data[ 2 ] = { point_t( h, h, 0.0f ), uv_t( 1.0f, 1.0f ) };

        data[ 3 ] = data[ 0 ];
        data[ 4 ] = data[ 2 ];
        data[ 5 ] = { point_t( h, -h, 0.0f ), uv_t( 1.0f, 0.0f ) };
    } );

    return gfx::geometry_object_t( "quad", gfx::primitive_type::triangles, std::move( vertices ) );
}

inline motor::graphics::image_object_t make_checkerboard( void_t )
{
    namespace gfx = motor::graphics;
    gfx::image_t image( gfx::image_t::dims_t( 16, 16 ) );

    image.update( []( gfx::image_ptr_t const, gfx::image_t::dims_in_t dims, void_ptr_t const data )
    {
        using pixel_t = motor::math::vector4< uint8_t >;
        auto * const pixels = static_cast< pixel_t * >( data );

        for( size_t y = 0; y < dims.y(); ++y )
        {
            for( size_t x = 0; x < dims.x(); ++x )
            {
                pixels[ y * dims.x() + x ] =
                    ( x + y ) % 2 == 0 ? pixel_t( 255 ) : pixel_t( 0, 0, 0, 255 );
            }
        }
    } );

    gfx::image_object_t checkerboard( "checker_board", std::move( image ) );
    checkerboard.set_wrap( gfx::texture_wrap_mode::wrap_s, gfx::texture_wrap_type::repeat );
    checkerboard.set_wrap( gfx::texture_wrap_mode::wrap_t, gfx::texture_wrap_type::repeat );

    return checkerboard;
}
} // namespace shader_quad
