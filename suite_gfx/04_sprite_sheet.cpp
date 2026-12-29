#include <motor/platform/global.h>

#include <motor/format/motor/motor_module.h>
#include <motor/gfx/sprite/sprite_render_2d.h>

#include "sprite_images.hpp"

#include <algorithm>
#include <iterator>

using namespace motor::core::types;

namespace
{
using point_t = motor::math::vec2f_t;
using rect_t = motor::math::vec4f_t;
using sheet_t = motor::gfx::sprite_sheet_t;
using source_t = motor::format::motor_document_t::sprite_sheet_t;

bool_t build_sheet( source_t const & source, point_t const & extent, sheet_t & sheet )
{
    rect_t const size( extent, extent );

    for( auto const & sprite : source.sprites )
    {
        auto const & geometry = sprite.animation;
        auto const rect = ( rect_t( geometry.rect ) + rect_t( 0.5f ) ) / size;
        auto const pivot = point_t( geometry.pivot ) / extent;

        sheet.rects.push_back( { rect, pivot } );
    }

    for( auto const & clip : source.animations )
    {
        sheet_t::animation animation{};
        animation.name = clip.name;

        for( auto const & frame : clip.frames )
        {
            auto const sprite = std::find_if( source.sprites.begin(), source.sprites.end(),
                [ & ]( auto const & s ) { return s.name == frame.sprite; } );

            if( sprite == source.sprites.end() || frame.duration == 0 )
            {
                std::fprintf(
                    stderr, "Invalid frame %s in %s.\n", frame.sprite.c_str(), clip.name.c_str() );
                return false;
            }

            size_t const index = size_t( std::distance( source.sprites.begin(), sprite ) );
            size_t const begin = animation.duration;
            animation.duration += frame.duration;
            animation.sprites.push_back( { index, begin, animation.duration } );
        }

        if( animation.duration == 0 )
        {
            return false;
        }

        auto object = std::find_if( sheet.objects.begin(), sheet.objects.end(),
            [ & ]( auto const & o ) { return o.name == clip.object; } );

        if( object == sheet.objects.end() )
        {
            sheet.objects.push_back( { clip.object, {} } );
            object = std::prev( sheet.objects.end() );
        }

        object->animations.emplace_back( std::move( animation ) );
    }

    return !sheet.objects.empty();
}

class sprite_sheet_app : public motor::application::app
{
    motor::graphics::image_object_t _texture;
    motor::gfx::sprite_render_2d_t _renderer;
    motor::vector< sheet_t > _sheets;
    size_t _animation_count = 0;
    size_t _elapsed_us = 0;

    bool_t load_sheets( motor::format::module_registry_ref_t modules, motor::io::database_ref_t db )
    {
        auto * item =
            modules.import_from( motor::io::location_t( "sprite_sheet.motor" ), &db ).get();
        motor::format::motor_document_t doc;

        if( auto * source = dynamic_cast< motor::format::motor_item_ptr_t >( item ) )
        {
            doc = std::move( source->doc );
        }

        motor::format::release( motor::move( item ) );

        if( doc.sprite_sheets.empty() )
        {
            return false;
        }

        motor::graphics::image_t images;

        for( auto const & source : doc.sprite_sheets )
        {
            auto const location =
                motor::io::location_t::from_path( motor::io::path_t( source.image.src ) );

            if( !sprite_images::append( images, location, modules, db ) )
            {
                return false;
            }
        }

        // Only the complete array gives us the shared dimensions for UVs and pivots.
        point_t const extent( images.get_dims().xy() );

        for( auto const & source : doc.sprite_sheets )
        {
            sheet_t sheet;

            if( !build_sheet( source, extent, sheet ) )
            {
                return false;
            }

            _sheets.emplace_back( std::move( sheet ) );
            _animation_count += source.animations.size();
        }

        _texture = sprite_images::make_texture( std::move( images ) );
        return true;
    }

    void_t on_init( void_t ) noexcept override
    {
        motor::io::database_t db( DATAPATH, "working", "data" );
        auto * modules = motor::format::global::register_default_modules(
            motor::shared( motor::format::module_registry_t() ) );

        bool_t const loaded = load_sheets( *modules, db );
        motor::release( motor::move( modules ) );

        if( !loaded )
        {
            std::fprintf( stderr, "Could not load sprite_sheet.motor.\n" );
            close();
            return;
        }

        _renderer.init( "sprite_sheet_renderer", "sprites" );

        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "Sprite sheet animations";
        create_window( window );
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t events ) noexcept override
    {
        if( events.close_changed )
        {
            close();
        }
    }

    void_t on_graphics( graphics_data_in_t gd ) noexcept override
    {
        if( _animation_count == 0 )
        {
            return;
        }

        _elapsed_us += gd.micro_dt;
        size_t const time_ms = _elapsed_us / 1000;
        float_t const spacing = 2.0f / float_t( _animation_count );
        float_t x = -1.0f + spacing * 0.5f;

        for( size_t slice = 0; slice < _sheets.size(); ++slice )
        {
            auto const & sheet = _sheets[ slice ];

            for( size_t object = 0; object < sheet.objects.size(); ++object )
            {
                auto const & clips = sheet.objects[ object ].animations;

                for( size_t i = 0; i < clips.size(); ++i )
                {
                    auto const sprite =
                        sheet.determine_sprite( object, i, time_ms % clips[ i ].duration );

                    _renderer.draw( 0, point_t( x, 0.0f ), motor::math::mat2f_t().identity(),
                        point_t( 12.0f, 16.0f ), sprite.rect, slice, sprite.pivot );

                    x += spacing;
                }
            }
        }

        _renderer.prepare_for_rendering();
    }

    void_t on_first_frame( window_id_t const, motor::graphics::gen4::frontend_ptr_t const fe,
        render_data_in_t ) noexcept override
    {
        fe->configure< motor::graphics::image_object_t >( &_texture );
        _renderer.configure( fe );
    }

    void_t on_render( window_id_t const, motor::graphics::gen4::frontend_ptr_t const fe,
        render_data_in_t ) noexcept override
    {
        _renderer.prepare_for_rendering( fe );
        _renderer.render( fe, 0 );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< sprite_sheet_app >();
}
