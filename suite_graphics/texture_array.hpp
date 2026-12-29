#pragma once

#include <motor/format/global.h>
#include <motor/format/future_items.hpp>
#include <motor/graphics/object/image_object.h>
#include <motor/io/database.h>

#include <cstdio>

namespace texture_array
{
using namespace motor::core::types;

inline bool_t load( motor::graphics::image_object_ref_t texture )
{
    motor::io::database_t db( DATAPATH, "working", "data" );
    auto * modules = motor::format::global::register_default_modules(
        motor::shared( motor::format::module_registry_t() ) );

    motor::graphics::image_t slices;

    for( size_t i = 0; i < 4; ++i )
    {
        motor::io::location_t const location( "images." + motor::to_string( i + 1 ) + ".png" );
        auto * item = modules->import_from( location, &db ).get();
        auto const * image = dynamic_cast< motor::format::image_item_cptr_t >( item );

        if( image && image->img && image->img->get_image_ptr() )
        {
            slices.append( *image->img );
        }

        motor::format::release( motor::move( item ) );

        if( slices.get_dims().z() != i + 1 )
        {
            std::fprintf(
                stderr, "Could not load texture layer %s.\n", location.as_string().c_str() );
            motor::release( motor::move( modules ) );
            return false;
        }
    }

    motor::release( motor::move( modules ) );

    texture = motor::graphics::image_object_t( "images", std::move( slices ) );
    texture.set_type( motor::graphics::texture_type::texture_2d_array );
    return true;
}
} // namespace texture_array
