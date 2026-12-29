#include <motor/platform/global.h>

#include <motor/format/global.h>
#include <motor/gfx/font/text_render_2d.h>
#include <motor/io/database.h>
#include <motor/property/property_sheet.hpp>

#include <cstdio>

using namespace motor::core::types;

namespace
{
using point_t = motor::math::vec2f_t;
using color_t = motor::math::vec4f_t;

class text_app : public motor::application::app
{
    motor::gfx::text_render_2d_t _renderer;
    bool_t _ready = false;
    uint_t _frame = 0;

    bool_t load_fonts( void_t )
    {
        motor::io::database_t db( DATAPATH, "working", "data" );
        auto * modules = motor::format::global::register_default_modules(
            motor::shared( motor::format::module_registry_t() ) );

        // LCD Solid is face 0. Mitimasu is face 1 in the same atlas.
        motor::vector< motor::io::location_t > const extra_fonts = {
            motor::io::location_t( "fonts.mitimasu.mitimasu.ttf" ) };

        auto settings = motor::shared( motor::property::property_sheet_t() );
        settings->set_value( "additional_locations", extra_fonts );
        settings->set_value< size_t >( "atlas_width", 128 );
        settings->set_value< size_t >( "atlas_height", 512 );
        settings->set_value< size_t >( "point_size", 90 );

        motor::io::location_t const font( "fonts.LCD_Solid.ttf" );
        auto * item = modules->import_from( font, &db, motor::move( settings ) ).get();
        auto * atlas = dynamic_cast< motor::format::glyph_atlas_item_ptr_t >( item );
        bool_t const loaded = atlas && atlas->obj;

        if( loaded )
        {
            _renderer.init( "text", motor::move( atlas->obj ), 2 );
        }

        motor::format::release( motor::move( item ) );
        motor::release( motor::move( modules ) );
        return loaded;
    }

    void_t on_init( void_t ) noexcept override
    {
        _ready = load_fonts();

        if( !_ready )
        {
            std::fprintf( stderr, "Could not load the LCD Solid and Mitimasu fonts.\n" );
            close();
            return;
        }

        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "2D text renderer";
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

    void_t on_graphics( graphics_data_in_t ) noexcept override
    {
        if( !_ready )
        {
            return;
        }

        color_t const white( 1.0f );

        // Text groups are rendered independently of the selected font.
        _renderer.draw_text( 0, 0, 10, point_t( 0.0f, -0.60f ), white, "Hello World Group 0!" );
        _renderer.draw_text( 1, 1, 25, point_t( 0.0f, -0.70f ), white, "Hello World Group 1!" );
        _renderer.draw_text(
            0, 1, 120, point_t( 0.0f, -0.50f ), white, motor::to_string( ++_frame ) );

        for( size_t i = 0; i < 10; ++i )
        {
            size_t const size = 25 - i * 2;
            float_t const y = 0.40f - 0.08f * float_t( i );
            auto const text =
                "Hello World! This is changing point (" + motor::to_string( size ) + ") size.";

            _renderer.draw_text( 0, 0, size, point_t( -0.8f, y ), white, text );
        }

        _renderer.prepare_for_rendering();
    }

    void_t on_first_frame( window_id_t const, motor::graphics::gen4::frontend_ptr_t const fe,
        render_data_in_t ) noexcept override
    {
        _renderer.configure( fe );
    }

    void_t on_render( window_id_t const, motor::graphics::gen4::frontend_ptr_t const fe,
        render_data_in_t ) noexcept override
    {
        _renderer.prepare_for_rendering( fe );
        _renderer.render( fe, 0 );
        _renderer.render( fe, 1 );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< text_app >();
}
