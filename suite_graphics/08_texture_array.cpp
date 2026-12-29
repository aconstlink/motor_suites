#include <motor/platform/global.h>

#include <motor/graphics/object/msl_object.h>

#include "shader_quad.hpp"
#include "texture_array.hpp"

using namespace motor::core::types;

namespace
{
namespace gfx = motor::graphics;
using frontend_t = gfx::gen4::frontend_ptr_t;

class texture_app : public motor::application::app
{
    gfx::geometry_object_t _quad;
    gfx::image_object_t _texture;
    gfx::msl_object_mtr_t _draw = nullptr;

    int_t _layer = 0;

    void_t on_init( void_t ) noexcept override
    {
        if( !texture_array::load( _texture ) )
        {
            close();
            return;
        }

        auto window = motor::application::window_info_t::create(
            100, 100, 1024, 512, motor::application::graphics_generation::gen4_auto );
        window.window_name = "Texture array - MSL";
        create_window( window );

        _quad = shader_quad::make_quad( 1.0f );

        _draw = motor::shared( gfx::msl_object_t( "texture_panels" ) );

        _draw->add( gfx::msl_api_type::msl_4_0, R"(
            config texture_panels
            {
                vertex_shader
                {
                    in vec3_t pos : position ;
                    in vec2_t tx : texcoord0 ;
                    out vec4_t pos : position ;
                    out vec2_t tx : texcoord0 ;

                    int_t u_panel ;

                    void main()
                    {
                        float_t offset = float_t( u_panel ) - 0.5 ;
                        vec2_t p = in.pos.xy ' vec2_t( 0.44, 0.88 ) + vec2_t( offset, 0.0 ) ;
                        out.pos = vec4_t( p, 0.0, 1.0 ) ;
                        out.tx = in.tx ;
                    }
                }

                pixel_shader
                {
                    in vec2_t tx : texcoord0 ;
                    out vec4_t color : color0 ;

                    tex2d_array_t u_tex ;
                    int_t u_panel ;
                    int_t u_layer ;

                    void main()
                    {
                        vec2_t coords = in.tx ;
                        int_t layer = u_layer ;

                        if( u_panel == 0 )
                        {
                            layer = int_t( dot( floor( in.tx * 2.0 ), vec2_t( 1.0, 2.0 ) ) ) ;
                            coords = fract( in.tx * 2.0 ) ;
                        }

                        out.color = texture( u_tex, vec3_t( coords, float_t( layer ) ) ) ;
                    }
                }
            }
        )" );

        _draw->link_geometry( _quad.name() );

        // Both panels sample the same texture. Only the right one follows the slider.
        for( int_t panel = 0; panel < 2; ++panel )
        {
            auto variables = motor::shared( gfx::variable_set_t() );
            variables->texture_variable( "u_tex" )->set( _texture.name() );
            variables->data_variable< int_t >( "u_panel" )->set( panel );
            variables->data_variable< int_t >( "u_layer" )->set( _layer );

            _draw->add_variable_set( motor::move( variables ) );
        }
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
        window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        fe->configure< gfx::geometry_object_t >( &_quad );
        fe->configure< gfx::image_object_t >( &_texture );
        fe->configure< gfx::msl_object_t >( _draw );
    }

    void_t on_render( window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        gfx::gen4::backend_t::render_detail_t detail;
        for( size_t panel = 0; panel < 2; ++panel )
        {
            detail.varset = panel;
            fe->render( _draw, detail );
        }
    }

    bool_t on_tool( window_id_t const, tool_data_ref_t ) noexcept override
    {
        if( ImGui::Begin( "Texture array" ) )
        {
            int_t const last = int_t( _texture.image().get_dims().z() ) - 1;
            if( ImGui::SliderInt( "Right panel layer", &_layer, 0, last ) )
            {
                auto const selected = _draw->borrow_variable_set( 1 );
                selected.vs->data_variable< int_t >( "u_layer" )->set( _layer );
            }
        }
        ImGui::End();

        return true;
    }

    void_t on_shutdown( void_t ) noexcept override
    {
        motor::release( motor::move( _draw ) );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< texture_app >();
}
