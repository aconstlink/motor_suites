#include <motor/platform/global.h>

#include <motor/graphics/object/msl_object.h>
#include <motor/noise/method/gradient_noise.h>

#include "shader_quad.hpp"

#include <algorithm>

using namespace motor::core::types;

namespace
{
namespace gfx = motor::graphics;

class noise_texture_app : public motor::application::app
{
    gfx::geometry_object_t _quad;
    gfx::image_object_t _texture;
    gfx::msl_object_mtr_t _shader = nullptr;

    int_t _seed = 127436;
    int_t _mixes = 3;
    bool_t _dirty = false;

    void_t generate_noise( void_t )
    {
        motor::noise::gradient_noise_t const noise( uint_t( _seed ), 8, uint_t( _mixes ) );

        _texture.image().update( [ &noise ]( gfx::image_ptr_t const, gfx::image_t::dims_in_t dims,
                                     void_ptr_t const data )
        {
            using pixel_t = motor::math::vector4< uint8_t >;
            auto * const pixels = static_cast< pixel_t * >( data );

            for( size_t y = 0; y < dims.y(); ++y )
            {
                for( size_t x = 0; x < dims.x(); ++x )
                {
                    motor::math::vec2f_t const uv(
                        float_t( x ) / float_t( dims.x() ), float_t( y ) / float_t( dims.y() ) );

                    float_t const sample = noise.noise( uv * 20.43f ) * 0.5f + 0.5f;
                    uint8_t const value = uint8_t( std::clamp( sample, 0.0f, 1.0f ) * 255.0f );

                    pixels[ y * dims.x() + x ] = pixel_t( value, value, value, 255 );
                }
            }
        } );
    }

    void_t on_init( void_t ) noexcept override
    {
        _quad = shader_quad::make_quad( 1.0f );
        _texture =
            gfx::image_object_t( "noise", gfx::image_t( gfx::image_t::dims_t( 1024, 1024 ) ) );
        generate_noise();

        _shader = motor::shared( gfx::msl_object_t( "display_noise" ) );
        _shader->add( gfx::msl_api_type::msl_4_0, R"(
            config display_noise
            {
                vertex_shader
                {
                    in vec3_t pos : position ;
                    in vec2_t tx : texcoord0 ;

                    out vec2_t tx : texcoord0 ;
                    out vec4_t pos : position ;

                    void main()
                    {
                        out.tx = in.tx ;
                        out.pos = vec4_t( in.pos, 1.0 ) ;
                    }
                }

                pixel_shader
                {
                    tex2d_t u_tex ;

                    in vec2_t tx : texcoord0 ;
                    out vec4_t color : color ;

                    void main()
                    {
                        out.color = texture( u_tex, in.tx ) ;
                    }
                }
            }
        )" );

        _shader->link_geometry( _quad.name() );

        auto vars = motor::shared( gfx::variable_set_t() );
        vars->texture_variable( "u_tex" )->set( _texture.name() );
        _shader->add_variable_set( motor::move( vars ) );

        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "CPU gradient noise texture";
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

    void_t on_first_frame(
        window_id_t const, gfx::gen4::frontend_ptr_t const fe, render_data_in_t ) noexcept override
    {
        fe->configure< gfx::geometry_object_t >( &_quad );
        fe->configure< gfx::image_object_t >( &_texture );
        fe->configure< gfx::msl_object_t >( _shader );
    }

    void_t on_render(
        window_id_t const, gfx::gen4::frontend_ptr_t const fe, render_data_in_t ) noexcept override
    {
        if( _dirty )
        {
            generate_noise();
            fe->update( &_texture );
            _dirty = false;
        }

        fe->render( _shader, gfx::gen4::backend_t::render_detail_t{} );
    }

    bool_t on_tool( window_id_t const, tool_data_ref_t ) noexcept override
    {
        if( ImGui::Begin( "Gradient noise" ) )
        {
            _dirty |= ImGui::SliderInt( "Seed", &_seed, 0, 150000 );
            _dirty |= ImGui::SliderInt( "Mix", &_mixes, 0, 7 );
        }
        ImGui::End();

        return true;
    }

    void_t on_shutdown( void_t ) noexcept override
    {
        motor::release( motor::move( _shader ) );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< noise_texture_app >();
}
