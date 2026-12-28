#include "format_test.hpp"

#include <motor/format/motor/motor_module.h>

#include <algorithm>
#include <utility>

using namespace motor::core::types;

namespace
{
using document_t = motor::format::motor_document_t;
using sheet_t = document_t::sprite_sheet_t;

document_t import_document( motor::format::module_registry_ref_t modules,
    motor::io::database_ref_t db, motor::io::location_cref_t location )
{
    auto * item = modules.import_from( location, &db ).get();
    document_t document;

    if( auto * source = dynamic_cast< motor::format::motor_item_ptr_t >( item ) )
    {
        document = std::move( source->doc );
    }
    else
    {
        std::fprintf( stderr, "Could not import %s.\n", location.as_string().c_str() );
    }

    motor::format::release( motor::move( item ) );
    return document;
}

bool_t check_sheet( motor::format::module_registry_ref_t modules, motor::io::database_ref_t db,
    sheet_t const & sheet )
{
    auto const location = motor::io::location_t::from_path( sheet.image.src );
    auto * item = modules.import_from( location, &db ).get();
    auto const * image = dynamic_cast< motor::format::image_item_cptr_t >( item );

    if( !image || !image->img || !image->img->get_image_ptr() )
    {
        std::fprintf( stderr, "Could not load %s.\n", sheet.image.src.c_str() );
        motor::format::release( motor::move( item ) );
        return false;
    }

    auto const dims = image->img->get_dims();
    motor::format::release( motor::move( item ) );

    for( auto const & sprite : sheet.sprites )
    {
        auto const & rect = sprite.animation.rect;

        if( rect.x() > rect.z() || rect.y() > rect.w() || rect.z() >= dims.x() ||
            rect.w() >= dims.y() )
        {
            std::fprintf( stderr, "Invalid rectangle for %s.\n", sprite.name.c_str() );
            return false;
        }
    }

    for( auto const & animation : sheet.animations )
    {
        if( animation.frames.empty() )
        {
            std::fprintf( stderr, "No frames in %s.\n", animation.name.c_str() );
            return false;
        }

        for( auto const & frame : animation.frames )
        {
            auto const sprite =
                std::ranges::find( sheet.sprites, frame.sprite, &sheet_t::sprite_t::name );

            if( sprite == sheet.sprites.end() || frame.duration == 0 )
            {
                std::fprintf( stderr, "Invalid frame %s in %s.\n", frame.sprite.c_str(),
                    animation.name.c_str() );
                return false;
            }
        }
    }

    return true;
}

bool_t same_sprite( sheet_t::sprite_cref_t a, sheet_t::sprite_cref_t b )
{
    auto const same_hit = []( sheet_t::sprite_t::hit_cref_t x, sheet_t::sprite_t::hit_cref_t y )
    {
        return x.name == y.name && x.rect.equal( y.rect ).all();
    };

    return a.name == b.name && a.animation.rect.equal( b.animation.rect ).all() &&
           a.animation.pivot.equal( b.animation.pivot ).all() &&
           a.collision.rect.equal( b.collision.rect ).all() &&
           std::ranges::equal( a.hits, b.hits, same_hit );
}

bool_t same_animation( sheet_t::animation_cref_t a, sheet_t::animation_cref_t b )
{
    auto const same_frame =
        []( sheet_t::animation_t::frame_cref_t x, sheet_t::animation_t::frame_cref_t y )
    {
        return x.sprite == y.sprite && x.duration == y.duration;
    };

    return a.name == b.name && a.object == b.object &&
           std::ranges::equal( a.frames, b.frames, same_frame );
}

bool_t same_sheet( sheet_t const & a, sheet_t const & b )
{
    return a.name == b.name && a.image.src == b.image.src &&
           std::ranges::equal( a.sprites, b.sprites, same_sprite ) &&
           std::ranges::equal( a.animations, b.animations, same_animation );
}

bool_t round_trip( motor::format::module_registry_ref_t modules, motor::io::database_ref_t db )
{
    auto const source =
        import_document( modules, db, motor::io::location_t( "sprite_sheet.motor" ) );
    auto const & sheets = source.sprite_sheets;

    if( sheets.size() != 2 )
    {
        std::fprintf( stderr, "Expected two sprite sheets.\n" );
        return false;
    }

    auto const & industrial = sheets[ 0 ];
    auto const & enemies = sheets[ 1 ];

    if( industrial.name != "industrial" || industrial.sprites.size() != 8 ||
        industrial.animations.size() != 1 || industrial.animations.front().name != "idle" ||
        industrial.animations.front().frames.size() != 8 )
    {
        std::fprintf( stderr, "Expected the eight-frame idle animation in industrial.\n" );
        return false;
    }

    if( enemies.name != "enemies" || enemies.sprites.size() != 12 ||
        enemies.animations.size() != 3 )
    {
        std::fprintf( stderr, "Expected twelve sprites and three animations in enemies.\n" );
        return false;
    }

    for( auto const & sheet : sheets )
    {
        if( !check_sheet( modules, db, sheet ) )
        {
            return false;
        }
    }

    motor::io::path_t const output( EXPORT_PATH );
    motor::io::location_t const location( "round_trip.motor" );

    motor::filesystem::create_directories( output );
    motor::filesystem::remove( output / location.as_path() );

    {
        motor::io::database_t writer( output );
        auto copy = motor::shared( motor::format::motor_item_t( document_t( source ) ) );
        auto * item = modules.export_to( location, &writer, motor::move( copy ) ).get();

        auto const * status = dynamic_cast< motor::format::status_item_cptr_t >( item );
        bool_t const exported = status && status->msg == "Exported motor document";
        motor::format::release( motor::move( item ) );

        if( !exported )
        {
            std::fprintf( stderr, "Could not export round_trip.motor.\n" );
            return false;
        }
    }

    // A fresh database indexes the file just written by the exporter.
    motor::io::database_t reader( output );
    auto const result = import_document( modules, reader, location );

    if( !std::ranges::equal( sheets, result.sprite_sheets, same_sheet ) )
    {
        std::fprintf( stderr, "Sprite sheet data changed during export and reimport.\n" );
        return false;
    }

    return true;
}
} // namespace

int_t main( void_t )
{
    return format_test::run( round_trip );
}
