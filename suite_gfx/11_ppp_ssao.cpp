// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include <motor/platform/global.h>
#include <motor/gfx/camera/generic_camera.h>
#include <motor/gfx/postprocess/hdr_postprocess_pipeline.h>
#include <motor/gfx/primitive/tri_render_3d.h>
#include <motor/math/utility/angle.hpp>
#include <motor/concurrent/global.h>
#include <motor/io/global.h>
#include <motor/log/global.h>
#include <motor/memory/global.h>

#include <cmath>

namespace this_file
{
using namespace motor::core::types;

class my_app : public motor::application::app
{
    motor_this_typedefs( my_app );
    using vec3_t = motor::math::vec3f_t;
    using vec4_t = motor::math::vec4f_t;
    using angle_t = motor::math::angle< float_t >;

    static constexpr uint_t width = 1280;
    static constexpr uint_t height = 720;
    motor::gfx::hdr_postprocess_pipeline_t _pipe{ width, height };
    motor::wire::inputs_ptr_t _ssao_inputs = nullptr; // borrowed from _pipe
    motor::gfx::tri_render_3d_t _tri;
    motor::gfx::generic_camera_t _camera;

    struct settings
    {
        bool_t ssao = true;
        bool_t ao_only = false;
        bool_t fxaa = true;
        bool_t walls = true;
        float_t radius = 0.75f;
        float_t bias = 0.05f;
        float_t strength = 2.5f;
        float_t lift = 0.0f;
        float_t angle = 24.0f;
        float_t elevation = 4.0f;
    } _settings;

    void_t on_init( void_t ) noexcept override
    {
        motor::application::window_info_t wi;
        wi.window_name = "11 | Screen-space ambient occlusion";
        wi.w = width;
        wi.h = height;
        wi.gen = motor::application::graphics_generation::gen4_auto;
        this_t::send_window_message( this_t::create_window( wi ),
            []( motor::application::app::window_view & wnd )
        {
            wnd.send_message( motor::application::show_message( { true } ) );
            wnd.send_message( motor::application::vsync_message_t( { true } ) );
        } );

        _camera.make_perspective_fov(
            width, height, angle_t::degree_to_radian( 43.0f ), 0.1f, 50.0f );
        _tri.init( "ssao.scene" );
        _pipe.init();
        _pipe.on_resize_window( width, height );
        _pipe.set_bloom_enabled( false );
        _ssao_inputs = _pipe.inputs().at( "ssao" );
        _pipe.set_map_to_screen_texture_temp( "gfx.postprocess.fb.full.hdr.3.0" );

        // The primitive renderer writes both color and depth in a single pass.
        _pipe.borrow_zpre_states()->access_render_state( 0,
            []( motor::graphics::render_state_sets_ref_t ss )
        {
            ss.clear_s.ss.do_color_clear = true;
            ss.clear_s.ss.clear_color = vec4_t( 1.0f );
            return true;
        } );
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t sv ) noexcept override
    {
        if( sv.close_changed ) this->close();
        if( sv.resize_changed && sv.resize_msg.w && sv.resize_msg.h )
            _pipe.on_resize_window( uint_t( sv.resize_msg.w ), uint_t( sv.resize_msg.h ) );
    }

    // With white surfaces the raw SSAO composite is exactly the visibility mask.
    void_t box( vec3_t const & lo, vec3_t const & hi, vec3_t const & color ) noexcept
    {
        auto const shade = [ & ]( float_t light )
        {
            return _settings.ao_only ? vec4_t( 1.0f ) : vec4_t( color * light, 1.0f );
        };
        vec3_t const x( hi.x() - lo.x(), 0, 0 );
        vec3_t const y( 0, hi.y() - lo.y(), 0 );
        vec3_t const z( 0, 0, hi.z() - lo.z() );

        _tri.draw_rect( lo + y, hi - x, hi, hi - z, shade( 1.0f ) );
        _tri.draw_rect( lo, lo + x, hi - y, lo + z, shade( 0.4f ) );
        _tri.draw_rect( lo + z, hi - y, hi, hi - x, shade( 0.75f ) );
        _tri.draw_rect( lo, lo + y, hi - z, lo + x, shade( 0.55f ) );
        _tri.draw_rect( lo + x, hi - z, hi, hi - y, shade( 0.5f ) );
        _tri.draw_rect( lo, lo + z, hi - x, lo + y, shade( 0.85f ) );
    }

    void_t draw_scene( void_t ) noexcept
    {
        vec3_t const plaster( 5.0f, 4.8f, 4.4f );
        vec3_t const stone( 3.4f, 3.8f, 4.3f );
        vec3_t const teal( 0.45f, 3.5f, 3.2f );
        vec3_t const clay( 7.0f, 1.7f, 0.6f );

        this_t::box( { -9, -0.2f, -6 }, { 9, 0, 8 }, plaster );
        if( _settings.walls )
        {
            this_t::box( { -4, 0, -3.2f }, { 7, 5, -3 }, plaster );
            this_t::box( { -4.2f, 0, -3 }, { -4, 5, 5 }, stone );
        }

        // Repeated inside corners, a narrow gap under a bench, and a movable contact.
        for( int_t i = 0; i < 5; ++i )
        {
            float_t const z = -0.55f * i;
            this_t::box( { -3.5f, 0, z - 0.55f }, { -1.35f, 0.38f * ( i + 1 ), z }, stone );
        }
        for( float_t const x : { 0.1f, 2.4f } )
            this_t::box( { x, 0, -1.9f }, { x + 0.28f, 0.95f, -0.65f }, teal );
        this_t::box( { -0.15f, 0.95f, -2.0f }, { 2.93f, 1.2f, -0.55f }, teal );
        this_t::box( { 1.55f, 1.2f, -1.65f }, { 2.3f, 1.95f, -0.9f }, plaster );

        float_t const y = _settings.lift;
        this_t::box( { -0.8f, y, 0.3f }, { 0.55f, y + 1.35f, 1.65f }, clay );
    }

    void_t on_graphics( motor::application::app::graphics_data_in_t ) noexcept override
    {
        float_t const a = angle_t::degree_to_radian( _settings.angle );
        _camera.look_at( { 7.0f * std::sin( a ), _settings.elevation, 7.0f * std::cos( a ) },
            { 0, 1, 0 }, { -0.5f, 0.85f, -0.3f } );

        _pipe.set_ssao( _settings.ssao, _camera.get_proj_matrix() );
        _pipe.set_fxaa_enabled( _settings.fxaa && !_settings.ao_only );
        _ssao_inputs->borrow_by_cast< motor::wire::is_float_t >( "radius" )
            ->set_value( _settings.radius );
        _ssao_inputs->borrow_by_cast< motor::wire::is_float_t >( "bias" )->set_value(
            _settings.bias );
        _ssao_inputs->borrow_by_cast< motor::wire::is_float_t >( "strength" )
            ->set_value( _settings.strength );

        this_t::draw_scene();
        _tri.set_view_proj( _camera.mat_view(), _camera.mat_proj() );
        _tri.prepare_for_rendering();
    }

    void_t on_first_frame( window_id_t const, motor::graphics::gen4::frontend_ptr_t fe,
        motor::application::app::render_data_in_t ) noexcept override
    {
        _pipe.init_render( fe );
        _tri.configure( fe );
    }

    void_t on_render( window_id_t const, motor::graphics::gen4::frontend_ptr_t fe,
        motor::application::app::render_data_in_t ) noexcept override
    {
        _tri.prepare_for_rendering( fe );
        fe->use( _pipe.borrow_hdr_fb( 0 ) );
        fe->push( _pipe.borrow_zpre_states() );
        _tri.render( fe );
        fe->pop( motor::graphics::gen4::backend::pop_type::render_state );
        fe->unuse( motor::graphics::gen4::backend::unuse_type::framebuffer );
        _pipe.render( fe, _settings.ao_only );
    }

    bool_t on_tool( window_id_t const, motor::application::app::tool_data_ref_t ) noexcept override
    {
        ImGui::SetNextWindowPos( ImVec2( 16, 16 ), ImGuiCond_FirstUseEver );
        ImGui::SetNextWindowSize( ImVec2( 310, 0 ), ImGuiCond_FirstUseEver );
        if( ImGui::Begin( "Ambient occlusion" ) )
        {
            if( ImGui::Checkbox( "SSAO", &_settings.ssao ) && !_settings.ssao )
                _settings.ao_only = false;
            ImGui::SameLine();
            if( ImGui::Checkbox( "AO only", &_settings.ao_only ) && _settings.ao_only )
                _settings.ssao = true;
            ImGui::SameLine();
            ImGui::BeginDisabled( _settings.ao_only );
            ImGui::Checkbox( "FXAA", &_settings.fxaa );
            ImGui::EndDisabled();
            ImGui::SliderFloat( "Radius", &_settings.radius, 0.01f, 5.0f, "%.2f" );
            ImGui::SliderFloat( "Bias", &_settings.bias, 0.0f, 0.5f, "%.3f" );
            ImGui::SliderFloat( "Strength", &_settings.strength, 0.0f, 8.0f, "%.2f" );
            ImGui::Separator();
            ImGui::SliderFloat( "Cube lift", &_settings.lift, 0.0f, 2.0f, "%.2f" );
            ImGui::SliderFloat( "Orbit", &_settings.angle, -25.0f, 65.0f, "%.0f deg" );
            ImGui::SliderFloat( "Eye height", &_settings.elevation, 1.0f, 7.0f, "%.2f" );
            ImGui::Checkbox( "Walls", &_settings.walls );
            ImGui::SameLine();
            if( ImGui::Button( "Reset" ) ) _settings = settings{};
        }
        ImGui::End();
        return true;
    }

    void_t on_last_frame( window_id_t const, motor::graphics::gen4::frontend_ptr_t fe,
        motor::application::app::render_data_in_t ) noexcept override
    {
        _pipe.release_render( fe );
    }

    void_t on_shutdown( void_t ) noexcept override
    {
        _tri.release();
        _ssao_inputs = nullptr;
        _pipe.release();
    }
};
} // namespace this_file

int main( void )
{
    motor::application::carrier_mtr_t carrier =
        motor::platform::global_t::create_carrier( motor::shared( this_file::my_app() ) );
    auto const ret = carrier->exec();
    motor::memory::release_ptr( carrier );
    motor::io::global::deinit();
    motor::concurrent::global::deinit();
    motor::log::global::deinit();
    motor::memory::global::dump_to_std();
    return ret;
}
