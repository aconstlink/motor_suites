#include <motor/platform/global.h>

#include <motor/gfx/sprite/sprite_render_2d.h>

#include "sprite_images.hpp"

#include <cmath>

using namespace motor::core::types;

namespace
{
using point_t = motor::math::vec2f_t;
using rect_t = motor::math::vec4f_t;
using frame_t = motor::math::mat2f_t;

class sprite_app : public motor::application::app
{
    motor::graphics::image_object_t _texture;
    motor::gfx::sprite_render_2d_t _renderer;
    float_t _angle = 0.0f;

    bool_t load_sprites( void_t )
    {
        motor::io::database_t db( DATAPATH, "working", "data" );
        auto * modules = motor::format::global::register_default_modules(
            motor::shared( motor::format::module_registry_t() ) );

        motor::graphics::image_t images;
        auto const append = [ & ]( motor::io::location_cref_t location )
        {
            return sprite_images::append( images, location, *modules, db );
        };

        // Array slices 0, 1 and 2 hold the character, enemy and tile.
        bool_t const loaded =
            append( motor::io::location_t( "images.industrial.industrial.v2.png" ) ) &&
            append( motor::io::location_t( "images.Paper-Pixels-8x8.Enemies.png" ) ) &&
            append( motor::io::location_t( "images.Paper-Pixels-8x8.Tiles.png" ) );

        motor::release( motor::move( modules ) );

        if( loaded )
        {
            _texture = sprite_images::make_texture( std::move( images ) );
        }

        return loaded;
    }

    void_t on_init( void_t ) noexcept override
    {
        if( !load_sprites() )
        {
            close();
            return;
        }

        _renderer.init( "sprite_renderer", "sprites" );

        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "2D sprite layers";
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
        auto const dims = _texture.image().get_dims();

        if( !dims.z() )
        {
            return;
        }

        // All three source rectangles use the dimensions of the padded texture array.
        point_t const extent( dims.xy() );
        rect_t const size( extent, extent );
        rect_t const character = rect_t( 18.0f, 114.0f, 29.0f, 127.0f ) / size;
        rect_t const enemy = rect_t( 34.0f, 89.0f, 40.0f, 96.0f ) / size;
        rect_t const tile = rect_t( 9.0f, 33.0f, 24.0f, 60.0f ) / size;

        _angle = std::fmod( _angle + gd.sec_dt, 2.0f * motor::math::constants< float_t >::pi() );

        auto const upright = frame_t().identity();
        auto const rotation = frame_t::make_rotation_matrix( _angle );

        // Draw the moving sprites first so the foreground can occlude them.
        for( size_t i = 0; i < 9; ++i )
        {
            float_t const x = -0.8f + 0.2f * float_t( i );
            float_t const y = 0.15f + 0.46f * std::sin( _angle * 2.0f + x * 4.0f );

            _renderer.draw( 0, point_t( x, y ), rotation, point_t( 9.0f, 12.0f ), enemy, 1 );
        }

        for( size_t i = 0; i < 5; ++i )
        {
            float_t const x = -0.8f + 0.4f * float_t( i );

            _renderer.draw(
                1, point_t( x, -0.36f ), upright, point_t( 9.0f, 12.0f ), character, 0 );
            _renderer.draw( 1, point_t( x, -0.66f ), upright, point_t( 6.0f, 8.0f ), tile, 2 );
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
        _renderer.render( fe, 1 );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< sprite_app >();
}
