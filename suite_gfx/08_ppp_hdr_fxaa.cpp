// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include <motor/platform/global.h>
#include <motor/gfx/postprocess/fxaa_stage.hpp>
#include <motor/graphics/object/framebuffer_object.h>
#include <motor/graphics/object/state_object.h>
#include <motor/concurrent/global.h>
#include <motor/io/global.h>
#include <motor/log/global.h>
#include <motor/memory/global.h>
#include <cmath>

namespace this_file
{
using namespace motor::core::types;
namespace gfx = motor::graphics;

// The test pipeline is deliberately LDR: hard edges -> Motor FXAA -> comparison.
// Both halves use the same source pixels. The UI is drawn after postprocessing.
class my_app : public motor::application::app
{
    motor_this_typedefs( my_app );
    using frontend_t = gfx::gen4::frontend_ptr_t;
    using backend_t = gfx::gen4::backend_t;
    using vec2_t = motor::math::vec2f_t;

    gfx::geometry_object_t _quad;
    gfx::state_object_t _state{ "fxaa.viewport" };
    gfx::framebuffer_object_t _source{ "fxaa.source" };
    gfx::framebuffer_object_t _filtered{ "fxaa.filtered" };
    gfx::msl_object_mtr_t _scene = nullptr;
    gfx::msl_object_mtr_t _display = nullptr;
    motor::gfx::fxaa_stage_t _fxaa;

    uint_t _width = 1280, _height = 720;
    bool_t _resize = false;
    int_t _view = 2;
    int_t _zoom = 0;
    bool_t _animate = false;
    float_t _angle = 12.0f;
    float_t _line_width = 1.0f;
    float_t _fixed = 0.0312f;
    float_t _relative = 0.166f;
    float_t _subpixel = 0.75f;

    void_t init_quad( void_t ) noexcept
    {
        auto vb = gfx::vertex_buffer_t()
                      .add_layout_element( gfx::vertex_attribute::position, gfx::type::tfloat,
                          gfx::type_struct::vec2 )
                      .resize( 6 )
                      .update< vec2_t >( []( vec2_t * p, size_t )
        {
            p[ 0 ] = { -1, -1 };
            p[ 1 ] = { -1, 1 };
            p[ 2 ] = { 1, 1 };
            p[ 3 ] = p[ 0 ];
            p[ 4 ] = p[ 2 ];
            p[ 5 ] = { 1, -1 };
        } );
        // fxaa_stage links this geometry by name.
        _quad = gfx::geometry_object_t(
            "gfx.postprocess.quad", gfx::primitive_type::triangles, std::move( vb ) );

        gfx::render_state_sets_t rss;
        rss.depth_s.do_change = true;
        rss.depth_s.ss.do_activate = false;
        rss.polygon_s.do_change = true;
        rss.polygon_s.ss.do_activate = false;
        rss.view_s.do_change = true;
        rss.view_s.ss.do_activate = true;
        rss.view_s.ss.vp = motor::math::vec4ui_t( 0, 0, _width, _height );
        _state.add_render_state_set( rss );
    }

    // Shared full-screen vertex shader for the pattern and the inspection pass.
    void_t init_pass( gfx::msl_object_t & pass, motor::string_cref_t pixel_shader,
        gfx::variable_set_mtr_safe_t vars ) noexcept
    {
        pass.add( gfx::msl_api_type::msl_4_0, "config " + pass.name() + R"(
        {
            vertex_shader
            {
                in vec2_t pos : position ;
                out vec2_t tx : texcoord0 ;
                out vec4_t pos : position ;
                void main()
                {
                    out.tx = in.pos * 0.5 + 0.5 ;
                    out.pos = vec4_t( in.pos, 0.0, 1.0 ) ;
                }
            }
            pixel_shader
            {
                in vec2_t tx : texcoord0 ;
                out vec4_t color : color ;
        )" + pixel_shader + "} }" );
        pass.link_geometry( _quad.name() );
        pass.add_variable_set( motor::move( vars ) );
    }

    void_t init_scene( void_t ) noexcept
    {
        auto vars = motor::shared( gfx::variable_set_t() );
        vars->data_variable< vec2_t >( "dims" )->set( { float_t( _width ), float_t( _height ) } );
        vars->data_variable< vec2_t >( "axis" )->set( { 1, 0 } );
        vars->data_variable< float_t >( "stroke" )->set( _line_width );
        this_t::init_pass( *_scene, R"(
            vec2_t dims ;
            vec2_t axis ;
            float_t stroke ;

            void main()
            {
                // Step functions only. Nothing smooths the edges before FXAA.
                vec2_t p = ( in.tx - vec2_t( 0.5, 0.45 ) ) ' dims ;
                float_t scale = min( dims.x / 1280.0, dims.y / 720.0 ) ;
                vec2_t q = vec2_t( dot( p, axis ), dot( p, vec2_t( -axis.y, axis.x ) ) ) / scale ;
                float_t r = length( q ) ;
                float_t w = stroke / scale ;
                vec3_t ink = vec3_t( 0.035, 0.065, 0.105 ) ;
                vec3_t paper = vec3_t( 0.94, 0.96, 0.98 ) ;
                vec3_t teal = vec3_t( 0.10, 0.82, 0.76 ) ;
                vec3_t orange = vec3_t( 1.0, 0.44, 0.17 ) ;
                vec3_t c = ink ;

                // Concentric rings and radial lines cover every edge orientation.
                if( r < 200.0 ) c = vec3_t( 0.065, 0.115, 0.18 ) ;
                if( abs( r - 202.0 ) < 0.5 * w ) c = teal ;
                if( abs( r - 193.0 ) < 1.5 * w ) c = paper ;
                if( r < 182.0 && r > 100.0 )
                {
                    vec2_t d = q ;
                    for( int_t i = 0; i < 12; ++i )
                    {
                        if( abs( d.y ) < w * 0.5 ) c = paper ;
                        if( abs( d.x ) < w * 0.5 ) c = paper ;
                        d = vec2_t( 0.991445 * d.x - 0.130526 * d.y,
                            0.130526 * d.x + 0.991445 * d.y ) ;
                    }
                    if( abs( q.y ) < 3.0 * w ) c = orange ;
                    if( abs( q.x ) < 3.0 * w ) c = teal ;
                }

                // High-contrast slanted steps with a narrow break through the middle.
                if( r < 92.0 )
                {
                    c = teal ;
                    if( q.y > 0.0 ) c = paper ;
                    if( abs( q.y ) < 3.0 || abs( q.x ) < 3.0 ) c = ink ;
                    if( r < 35.0 ) c = ink ;
                    if( r < 26.0 ) c = orange ;
                    if( abs( q.y ) < 0.5 * w ) c = paper ;
                }

                // Low-contrast samples for the skip thresholds.
                vec2_t bar = p / scale ;
                if( abs( bar.x ) < 224.0 && bar.y < -227.0 && bar.y > -272.0 )
                {
                    float_t k = floor( ( bar.x + 224.0 ) / 56.0 ) ;
                    float_t x = bar.x + 196.0 - k * 56.0 ;
                    if( abs( x ) < 25.0 && bar.y + 250.0 > 0.38 * x )
                        c = ink + as_vec3( 0.012 * ( k + 1.0 ) * ( k + 1.0 ) ) ;
                }
                out.color = vec4_t( c, 1.0 ) ;
            }
        )",
            motor::move( vars ) );
    }

    void_t init_display( void_t ) noexcept
    {
        auto vars = motor::shared( gfx::variable_set_t() );
        vars->texture_variable( "original" )->set( _source.name() + ".0" );
        vars->texture_variable( "filtered" )->set( _filtered.name() + ".0" );
        vars->data_variable< int_t >( "mode" )->set( _view );
        vars->data_variable< float_t >( "zoom" )->set( 1.0f );
        this_t::init_pass( *_display, R"(
            tex2d_t original ;
            tex2d_t filtered ;
            int_t mode ;
            float_t zoom ;

            void main()
            {
                vec2_t dims = texture_dims( original ) ;
                vec2_t uv = in.tx ;
                if( mode == 2 )
                {
                    if( uv.x < 0.5 ) uv.x += 0.25 ;
                    else uv.x -= 0.25 ;
                }
                // Sample pixel centers so magnification cannot introduce its own filtering.
                vec2_t center = vec2_t( 0.5, 0.45 ) ;
                uv = center + ( uv - center ) / zoom ;
                uv = ( floor( uv ' dims ) + 0.5 ) / dims ;
                vec3_t a = rt_texture( original, uv ).xyz ;
                vec3_t c = a ;
                if( mode != 0 )
                {
                    vec3_t b = rt_texture( filtered, uv ).xyz ;
                    if( mode == 1 || ( mode == 2 && in.tx.x >= 0.5 ) ) c = b ;
                    if( mode == 3 ) c = abs( b - a ) * 4.0 ;
                }
                if( mode == 2 && abs( in.tx.x - 0.5 ) * dims.x < 1.0 ) c = as_vec3( 0.25 ) ;
                out.color = vec4_t( c, 1.0 ) ;
            }
        )",
            motor::move( vars ) );
    }

    void_t on_init( void_t ) noexcept override
    {
        motor::application::window_info_t wi;
        wi.window_name = "08 | FXAA";
        wi.w = 1280;
        wi.h = 720;
        wi.gen = motor::application::graphics_generation::gen4_auto;
        this_t::send_window_message( this_t::create_window( wi ),
            []( motor::application::app::window_view & wnd )
        {
            wnd.send_message( motor::application::show_message( { true } ) );
            wnd.send_message( motor::application::vsync_message_t( { true } ) );
        } );

        this_t::init_quad();
        _source.set_target( gfx::color_target_type::rgba_uint_8 );
        _filtered.set_target( gfx::color_target_type::rgba_uint_8 );
        _scene = motor::shared( gfx::msl_object_t( "fxaa.chart" ) );
        _display = motor::shared( gfx::msl_object_t( "fxaa.compare" ) );
        this_t::init_scene();
        _fxaa.init( _source.name() + ".0" );
        this_t::init_display();
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t sv ) noexcept override
    {
        if( sv.close_changed ) this->close();
        if( sv.resize_changed && sv.resize_msg.w && sv.resize_msg.h )
        {
            _width = uint_t( sv.resize_msg.w );
            _height = uint_t( sv.resize_msg.h );
            _resize = true;
        }
    }

    void_t update_settings( void_t ) noexcept
    {
        auto * scene = _scene->borrow_variable_set( 0 ).vs;
        float_t const a = _angle * 0.017453293f;
        scene->data_variable< vec2_t >( "axis" )->set( { std::cos( a ), std::sin( a ) } );
        scene->data_variable< float_t >( "stroke" )->set( _line_width );
        scene->data_variable< vec2_t >( "dims" )->set( { float_t( _width ), float_t( _height ) } );
        auto * display = _display->borrow_variable_set( 0 ).vs;
        display->data_variable< int_t >( "mode" )->set( _view );
        display->data_variable< float_t >( "zoom" )->set( float_t( 1 << _zoom ) );

        auto & inputs = _fxaa.borrow_inputs();
        using slot_t = motor::wire::is_float_t;
        inputs.borrow_by_cast< slot_t >( "fixed_threshold" )->set_value( _fixed );
        inputs.borrow_by_cast< slot_t >( "relative_threshold" )->set_value( _relative );
        inputs.borrow_by_cast< slot_t >( "subpixel_blending" )->set_value( _subpixel );
    }

    void_t on_graphics( graphics_data_in_t gd ) noexcept override
    {
        if( _animate ) _angle = std::fmod( _angle + gd.sec_dt * 8.0f, 360.0f );
        this_t::update_settings();
    }

    void_t resize_targets( frontend_t fe ) noexcept
    {
        _resize = false;
        _source.resize( _width, _height );
        _filtered.resize( _width, _height );
        _state.access_render_state( 0, [ this ]( gfx::render_state_sets_ref_t s )
        {
            s.view_s.ss.vp = motor::math::vec4ui_t( 0, 0, _width, _height );
            return true;
        } );
        fe->configure< gfx::framebuffer_object_t >( &_source );
        fe->configure< gfx::framebuffer_object_t >( &_filtered );
        fe->configure< gfx::state_object_t >( &_state );
    }

    void_t on_first_frame( window_id_t const, frontend_t fe, render_data_in_t ) noexcept override
    {
        this_t::resize_targets( fe );
        fe->configure< gfx::geometry_object_t >( &_quad );
        fe->configure< gfx::msl_object_t >( _scene );
        _fxaa.init_graphics( fe );
        fe->configure< gfx::msl_object_t >( _display );
    }

    void_t on_render( window_id_t const, frontend_t fe, render_data_in_t ) noexcept override
    {
        if( _resize ) this_t::resize_targets( fe );
        using status_t = motor::gfx::postprocess_status_t;
        if( status_t::from_state( fe->decode( _scene ), "scene" ).state !=
                status_t::state_type::ready ||
            status_t::from_state( fe->decode( _display ), "display" ).state !=
                status_t::state_type::ready ||
            ( _view != 0 && _fxaa.check_status( fe ).state != status_t::state_type::ready ) )
            return;

        backend_t::render_detail_t detail;
        fe->push( &_state );
        fe->use( &_source );
        fe->render( _scene, detail );
        fe->unuse( backend_t::unuse_type::framebuffer );
        if( _view != 0 )
        {
            fe->use( &_filtered );
            _fxaa.render( fe );
            fe->unuse( backend_t::unuse_type::framebuffer );
        }
        fe->render( _display, detail );
        fe->pop( backend_t::pop_type::render_state );
    }

    bool_t on_tool( window_id_t const, tool_data_ref_t ) noexcept override
    {
        auto const size = ImGui::GetIO().DisplaySize;
        if( _view == 2 )
        {
            auto * draw = ImGui::GetBackgroundDrawList();
            for( float_t x : { 0.25f * size.x, 0.75f * size.x } )
                draw->AddRectFilled( ImVec2( x - 46, size.y - 33 ), ImVec2( x + 46, size.y - 10 ),
                    IM_COL32( 10, 20, 32, 235 ), 4.0f );
            draw->AddText( ImVec2( size.x * 0.25f - 28, size.y - 28 ),
                IM_COL32( 230, 240, 250, 255 ), "ORIGINAL" );
            draw->AddText(
                ImVec2( size.x * 0.75f - 14, size.y - 28 ), IM_COL32( 38, 210, 192, 255 ), "FXAA" );
        }

        ImGui::SetNextWindowPos(
            ImVec2( size.x * 0.5f, 12 ), ImGuiCond_FirstUseEver, ImVec2( 0.5f, 0 ) );
        if( ImGui::Begin( "FXAA", nullptr, ImGuiWindowFlags_AlwaysAutoResize ) )
        {
            ImGui::PushItemWidth( 120 );
            bool_t const wide = size.x >= 780.0f;
            ImGui::Combo( "View", &_view, "Off\0On\0Side by side\0Difference x4\0" );
            ImGui::SameLine();
            ImGui::SetNextItemWidth( 70 );
            ImGui::Combo( "Zoom", &_zoom,
                "1x\0"
                "2x\0"
                "4x\0"
                "8x\0" );
            if( wide ) ImGui::SameLine();
            ImGui::SliderFloat(
                "Angle", &_angle, 0.0f, 360.0f, "%.1f deg", ImGuiSliderFlags_AlwaysClamp );
            ImGui::SameLine();
            ImGui::Checkbox( "Rotate", &_animate );
            if( wide ) ImGui::SameLine();
            ImGui::SliderFloat(
                "Line", &_line_width, 0.5f, 4.0f, "%.1f px", ImGuiSliderFlags_AlwaysClamp );

            ImGui::BeginDisabled( _view == 0 );
            ImGui::SliderFloat(
                "Fixed threshold", &_fixed, 0.005f, 0.1f, "%.4f", ImGuiSliderFlags_AlwaysClamp );
            if( wide ) ImGui::SameLine();
            ImGui::SliderFloat( "Relative threshold", &_relative, 0.063f, 0.333f, "%.3f",
                ImGuiSliderFlags_AlwaysClamp );
            if( wide ) ImGui::SameLine();
            ImGui::SliderFloat(
                "Subpixel", &_subpixel, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp );
            ImGui::EndDisabled();
            ImGui::SameLine();
            if( ImGui::Button( "Reset" ) )
            {
                _view = 2;
                _zoom = 0;
                _animate = false;
                _angle = 12.0f;
                _line_width = 1.0f;
                _fixed = 0.0312f;
                _relative = 0.166f;
                _subpixel = 0.75f;
            }
            ImGui::PopItemWidth();
        }
        ImGui::End();
        return true;
    }

    void_t on_last_frame( window_id_t const, frontend_t fe, render_data_in_t ) noexcept override
    {
        fe->release< gfx::msl_object_t >( _display );
        _fxaa.release_graphics( fe );
        fe->release< gfx::msl_object_t >( _scene );
        fe->release< gfx::geometry_object_t >( &_quad );
        fe->release< gfx::framebuffer_object_t >( &_source );
        fe->release< gfx::framebuffer_object_t >( &_filtered );
        fe->release< gfx::state_object_t >( &_state );
    }

    void_t on_shutdown( void_t ) noexcept override
    {
        _fxaa.release();
        motor::release( motor::move( _display ) );
        motor::release( motor::move( _scene ) );
    }
};
} // namespace this_file

int main( void )
{
    motor::application::carrier_mtr_t carrier =
        motor::platform::global_t::create_carrier( motor::shared( this_file::my_app() ) );
    auto const ret = carrier->exec();
    motor::release( motor::move( carrier ) );
    motor::io::global::deinit();
    motor::concurrent::global::deinit();
    motor::log::global::deinit();
    motor::memory::global::dump_to_std();
    return ret;
}