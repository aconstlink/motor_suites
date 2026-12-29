#pragma once

#include <motor/format/future_items.hpp>
#include <motor/format/global.h>
#include <motor/graphics/object/image_object.h>
#include <motor/io/database.h>

#include <cstdio>
#include <utility>

namespace sprite_images
{
using namespace motor::core::types;

inline bool_t append( motor::graphics::image_ref_t images, motor::io::location_cref_t location,
    motor::format::module_registry_ref_t modules, motor::io::database_ref_t db )
{
    auto const depth = images.get_dims().z();
    auto * item = modules.import_from( location, &db ).get();
    auto const * image = dynamic_cast< motor::format::image_item_cptr_t >( item );

    if( image && image->img && image->img->get_image_ptr() )
    {
        images.append( *image->img );
    }

    motor::format::release( motor::move( item ) );

    if( images.get_dims().z() != depth + 1 )
    {
        std::fprintf( stderr, "Could not append sprite image %s.\n", location.as_string().c_str() );
        return false;
    }

    return true;
}

inline motor::graphics::image_object_t make_texture( motor::graphics::image_rref_t images )
{
    using namespace motor::graphics;

    image_object_t texture( "sprites", std::move( images ) );
    texture.set_type( texture_type::texture_2d_array );

    return texture;
}
} // namespace sprite_images
