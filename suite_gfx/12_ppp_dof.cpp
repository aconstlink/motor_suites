// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include <motor/platform/global.h>
#include <motor/gfx/camera/generic_camera.h>
#include <motor/gfx/postprocess/hdr_postprocess_pipeline.h>
#include <motor/gfx/primitive/tri_render_3d.h>
#include <motor/math/utility/angle.hpp>
#include <motor/math/utility/constants.hpp>
#include <motor/math/utility/fn.hpp>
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
    using frontend_t = motor::graphics::gen4::frontend_ptr_t;
    using backend_t = motor::graphics::gen4::backend_t;

    static constexpr uint_t width = 1280;
    static constexpr uint_t height = 720;
    static constexpr float_t floor_y = -1.5f;
    static constexpr float_t near_target = 4.0f;
    static constexpr float_t middle_target = 8.0f;
    static constexpr float_t far_target = 16.0f;

    motor::gfx::hdr_postprocess_pipeline_t _pipe{ width, height };
    motor::wire::inputs_ptr_t _inputs = nullptr; // borrowed from the pipeline
    motor::gfx::generic_camera_t _camera;
    motor::gfx::tri_render_3d_t _scene;
    motor::gfx::tri_render_3d_t _highlights;
    motor::gfx::tri_render_3d_t _glints;

    struct glint_source
    {
        vec3_t position;
        vec3_t color;
    };
    motor::vector< glint_source > _glint_sources;
    int_t _glint_width = 0;
    int_t _glint_height = 0;
    bool_t _constant_energy = false;
    bool_t _upload_glints = false;

    struct settings
    {
        bool_t dof = true;
        bool_t bloom = false;
        bool_t fxaa = true;
        bool_t highlights = true;
        int_t glint_width = 3;
        int_t glint_height = 3;
        bool_t constant_energy = false;
        bool_t auto_cycle = false;
        float_t focus_distance = middle_target;
        float_t focus_seconds = 1.0f;
        float_t hold_seconds = 0.75f;
        float_t focus_range = 0.4f;
        float_t aperture = 18.0f;
        float_t max_blur = 12.0f;
        int_t bokeh_shape = 0;
    } _settings;

    struct focus_transition
    {
        float_t start = middle_target;
        float_t target = middle_target;
        float_t progress = 1.0f;
        float_t held = 0.0f;
    } _focus;

    void_t focus_on( float_t const distance, bool_t const cycle = false ) noexcept
    {
        _settings.auto_cycle = cycle;
        _focus = { _settings.focus_distance, distance, 0.0f };
    }

    void_t next_focus( void_t ) noexcept
    {
        // Pass through the middle chart in both directions.
        float_t const end = _focus.start < middle_target ? far_target : near_target;
        this_t::focus_on( _settings.focus_distance == middle_target ? end : middle_target, true );
    }

    void_t stop_focus( void_t ) noexcept
    {
        _settings.auto_cycle = false;
        _focus = focus_transition{};
    }

    void_t update_focus( float_t const seconds ) noexcept
    {
        if( !_settings.dof ) return;
        if( _focus.progress >= 1.0f )
        {
            if( !_settings.auto_cycle ) return;
            _focus.held += seconds;
            if( _focus.held < _settings.hold_seconds ) return;
            this_t::next_focus();
        }

        using fn_t = motor::math::fn< float_t >;
        _focus.progress = fn_t::saturate( _focus.progress + seconds / _settings.focus_seconds );
        _settings.focus_distance =
            fn_t::lerp( fn_t::smooth_step( _focus.progress ), _focus.start, _focus.target );
    }

    // Fine spokes test sharpness, concentric rings make edge bleeding easy to spot.
    void_t target( vec3_t const & center, float_t const radius, vec4_t const & accent ) noexcept
    {
        vec4_t const dark( 0.035f, 0.05f, 0.08f, 1.0f );
        vec4_t const paper( 12.0f, 11.5f, 10.0f, 1.0f );
        vec4_t const steel( 0.95f, 1.25f, 1.55f, 1.0f );
        vec3_t const foot( center.x(), floor_y, center.z() - 0.02f );
        vec3_t const post( radius * 0.055f, 0, 0 );
        vec3_t const top( foot.x(), center.y(), foot.z() );
        _scene.draw_rect( foot - post, foot + post, top + post, top - post, steel );

        constexpr uint_t steps = 96;
        auto const radial = [ radius ]( uint_t const i )
        {
            float_t const a =
                motor::math::constants< float_t >::pix2() * float_t( i % steps ) / float_t( steps );
            return vec3_t( std::cos( a ) * radius, std::sin( a ) * radius, 0 );
        };

        for( uint_t i = 0; i < steps; ++i )
        {
            auto const a = radial( i );
            auto const b = radial( i + 1 );
            auto const ring = [ & ](
                                  float_t const inner, float_t const outer, vec4_t const & color )
            {
                _scene.draw_rect( center + a * inner, center + a * outer, center + b * outer,
                    center + b * inner, color );
            };

            _scene.draw( center, center + a * 0.08f, center + b * 0.08f, accent );
            ring( 0.08f, 0.74f, ( i / 2 ) % 2 == 0 ? paper : dark );
            ring( 0.74f, 0.78f, dark );
            ring( 0.78f, 0.81f, paper );
            ring( 0.81f, 0.91f, i % 4 == 0 ? paper : dark );
            ring( 0.91f, 0.98f, accent );
            ring( 0.98f, 1.0f, dark );
        }
    }

    // Keep the apparent emitter size constant at every depth.
    void_t light_point( motor::gfx::tri_render_3d_t & batch, vec3_t const & p, vec4_t const & color,
        float_t const width_px = 3.0f, float_t const height_px = 3.0f ) const noexcept
    {
        float_t const unit = -p.z() / ( height * _camera.get_proj_matrix()[ 5 ] );
        vec3_t const dx( unit * width_px, 0, 0 );
        vec3_t const dy( 0, unit * height_px, 0 );
        batch.draw_rect( p - dx - dy, p + dx - dy, p + dx + dy, p - dx + dy, color );
    }

    void_t update_glints( void_t ) noexcept
    {
        if( _glint_width == _settings.glint_width && _glint_height == _settings.glint_height &&
            _constant_energy == _settings.constant_energy )
            return;

        _glint_width = _settings.glint_width;
        _glint_height = _settings.glint_height;
        _constant_energy = _settings.constant_energy;
        float_t const w = float_t( _glint_width );
        float_t const h = float_t( _glint_height );
        float_t const gain = _constant_energy ? 9.0f / ( w * h ) : 1.0f;
        for( auto const & source : _glint_sources )
        {
            this_t::light_point(
                _glints, source.position, vec4_t( source.color * gain, 1.0f ), w, h );
        }
        _glints.prepare_for_rendering();
        _upload_glints = true;
    }

    void_t chrome_ball( float_t const x, float_t const depth, float_t const radius ) noexcept
    {
        vec3_t const center( x, floor_y + radius, -depth );
        vec3_t const view = ( -center ).normalized();
        vec3_t const right = vec3_t( 0, 1, 0 ).crossed( view ).normalized();
        vec3_t const up = view.crossed( right );

        // Darken the contact patch on the checkerboard.
        constexpr uint_t rings = 18, slices = 48;
        float_t const turn = motor::math::constants< float_t >::pix2();
        vec3_t const foot( x, floor_y + 0.003f, -depth );
        for( uint_t j = 0; j < slices; ++j )
        {
            float_t const a = turn * j / slices;
            float_t const b = turn * ( j + 1 ) / slices;
            vec3_t const u = vec3_t( std::cos( a ), 0, std::sin( a ) ) * radius;
            vec3_t const v = vec3_t( std::cos( b ), 0, std::sin( b ) ) * radius;
            _highlights.draw( foot, foot + u, foot + v, { 0, 0, 0, 0.65f } );
            _highlights.draw_rect(
                foot + u, foot + u * 1.4f, foot + v * 1.4f, foot + v, { 0, 0, 0, 0.25f } );
        }

        // Bake sky and floor reflections for the fixed camera.
        auto const normal = [ & ]( uint_t const ring, uint_t const slice )
        {
            float_t const a = turn * 0.25f * ring / rings;
            float_t const b = turn * ( slice % slices ) / slices;
            return view * std::cos( a ) +
                   ( right * std::cos( b ) + up * std::sin( b ) ) * std::sin( a );
        };
        for( uint_t i = 0; i < rings; ++i )
        {
            auto a = normal( i, 0 );
            auto b = normal( i + 1, 0 );
            for( uint_t j = 1; j <= slices; ++j )
            {
                auto const c = normal( i + 1, j );
                auto const d = normal( i, j );
                auto const n = ( a + b + c + d ).normalized();
                float_t const facing = n.dot( view );
                float_t const y = 2.0f * facing * n.y() - view.y();
                float_t const sky = y > 0.0f ? 0.12f + 2.6f * y * y : 0.1f - 0.55f * y;
                float_t const light = sky + 2.2f * std::pow( 1.0f - facing, 4.0f );
                vec4_t const color( vec3_t( 0.65f, 0.84f, 1.0f ) * light, 1.0f );
                _highlights.draw(
                    center + a * radius, center + b * radius, center + c * radius, color );
                if( i > 0 )
                    _highlights.draw(
                        center + a * radius, center + c * radius, center + d * radius, color );
                a = d;
                b = c;
            }
        }

        // The half vector gives the surface normal of each point reflection.
        auto const glint = [ & ]( vec3_t const & direction, vec3_t const & color )
        {
            auto const n = ( view + direction.normalized() ).normalized();
            auto const base = center + n * radius + view * ( 0.003f * depth );
            // Move the entire quad in front of the sphere along the same camera ray.
            auto const p = base * ( ( depth - radius - 0.001f ) / -base.z() );
            _glint_sources.push_back( { p, color } );
        };
        glint( { -0.85f, 0.65f, 0.2f }, { 900, 520, 160 } );
        glint( { 1.0f, 0.35f, 0.05f }, { 100, 440, 780 } );
    }

    void_t init_scene( void_t ) noexcept
    {
        _scene.init( "dof.scene" );
        _scene.set_view_proj( _camera.get_view_matrix(), _camera.get_proj_matrix() );

        this_t::target( { -0.98f, -0.25f, -near_target }, 0.67f, { 15.0f, 1.4f, 0.6f, 1.0f } );
        this_t::target( { 1.05f, 0.1f, -middle_target }, 1.12f, { 0.2f, 12.0f, 8.0f, 1.0f } );
        this_t::target( { 7.05f, 0.78f, -far_target }, 1.96f, { 18.0f, 7.0f, 0.4f, 1.0f } );

        // A continuous depth gradient.
        for( int_t z = 2; z < 28; ++z )
        {
            for( int_t x = -z; x < z; ++x )
            {
                vec3_t const p( float_t( x ), floor_y, -float_t( z ) );
                vec3_t const dx( 1, 0, 0 );
                vec3_t const dz( 0, 0, -1 );
                auto const color = ( x + z ) % 2 == 0 ? vec4_t( 0.22f, 0.38f, 0.58f, 1.0f )
                                                      : vec4_t( 0.55f, 0.85f, 1.1f, 1.0f );
                _scene.draw_rect( p, p + dx, p + dx + dz, p + dz, color );
            }
        }

        for( int_t i = -16; i <= 16; ++i )
        {
            float_t const x = float_t( i );
            vec3_t const p( x, 5.6f + 1.25f * std::cos( x * 0.39f ), -24.0f );
            auto const color = i % 3 == 0 ? vec4_t( 22, 116, 164, 1 ) : vec4_t( 174, 76, 15, 1 );
            this_t::light_point( _scene, p, color );
        }

        _scene.prepare_for_rendering();

        _highlights.init( "dof.highlights" );
        _highlights.set_view_proj( _camera.get_view_matrix(), _camera.get_proj_matrix() );
        this_t::chrome_ball( -2.2f, near_target + 0.2f, 0.24f );
        this_t::chrome_ball( 1.2f, near_target + 0.2f, 0.21f );
        this_t::chrome_ball( -0.18f, middle_target + 0.25f, 0.27f );
        this_t::chrome_ball( 3.8f, middle_target + 0.25f, 0.26f );
        this_t::chrome_ball( -8.7f, far_target + 0.35f, 0.36f );
        _highlights.prepare_for_rendering();

        _glints.init( "dof.glints" );
        _glints.set_view_proj( _camera.get_view_matrix(), _camera.get_proj_matrix() );
    }

    void_t on_init( void_t ) noexcept override
    {
        motor::application::window_info_t wi;
        wi.window_name = "12 | Depth of field";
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
            width, height, motor::math::angle< float_t >::degree_to_radian( 43.0f ), 0.1f, 50.0f );
        _camera.look_at( { 0, 0, 0 }, { 0, 1, 0 }, { 0, 0, -1 } );
        this_t::init_scene();

        _pipe.init();
        _pipe.on_resize_window( width, height );
        _inputs = _pipe.inputs().at( "dof" );
        _pipe.borrow_zpre_states()->access_render_state( 0,
            []( motor::graphics::render_state_sets_ref_t ss )
        {
            ss.clear_s.ss.do_color_clear = true;
            ss.clear_s.ss.clear_color = vec4_t( 0.075f, 0.15f, 0.3f, 1.0f );
            return true;
        } );
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t sv ) noexcept override
    {
        if( sv.close_changed ) this->close();
        if( sv.resize_changed && sv.resize_msg.w && sv.resize_msg.h )
        {
            _pipe.on_resize_window( uint_t( sv.resize_msg.w ), uint_t( sv.resize_msg.h ) );
        }
    }

    void_t on_graphics( motor::application::app::graphics_data_in_t gd ) noexcept override
    {
        this_t::update_focus( gd.sec_dt );
        this_t::update_glints();
        _pipe.set_dof( _settings.dof, _camera.get_proj_matrix() );
        _pipe.set_bloom_enabled( _settings.bloom );
        _pipe.set_fxaa_enabled( _settings.fxaa );

        auto const set = [ this ]( char_cptr_t const name, float_t const value )
        {
            _inputs->borrow_by_cast< motor::wire::is_float_t >( name )->set_value( value );
        };
        set( "focus_distance", _settings.focus_distance );
        set( "focus_range", _settings.focus_range );
        set( "aperture", _settings.aperture );
        set( "max_blur", _settings.max_blur );
        _inputs->borrow_by_cast< motor::wire::input_slot< int_t > >( "bokeh_shape" )
            ->set_value( _settings.bokeh_shape );
    }

    void_t on_first_frame( window_id_t const, frontend_t const fe,
        motor::application::app::render_data_in_t ) noexcept override
    {
        _pipe.init_render( fe );
        _scene.configure( fe );
        _highlights.configure( fe );
        _glints.configure( fe );
        _upload_glints = false;
    }

    void_t on_render( window_id_t const, frontend_t const fe,
        motor::application::app::render_data_in_t ) noexcept override
    {
        if( _upload_glints )
        {
            _glints.prepare_for_rendering( fe );
            _upload_glints = false;
        }
        fe->use( _pipe.borrow_hdr_fb( 0 ) );
        fe->push( _pipe.borrow_zpre_states() );
        _scene.render( fe );
        if( _settings.highlights )
        {
            _highlights.render( fe );
            _glints.render( fe );
        }
        fe->pop( backend_t::pop_type::render_state );
        fe->unuse( backend_t::unuse_type::framebuffer );
        _pipe.render( fe );
    }

    bool_t on_tool( window_id_t const, motor::application::app::tool_data_ref_t ) noexcept override
    {
        ImGui::SetNextWindowPos( ImVec2( 16, 16 ), ImGuiCond_FirstUseEver );
        ImGui::SetNextWindowSize( ImVec2( 320, 0 ), ImGuiCond_Once );
        if( ImGui::Begin( "Depth of field" ) )
        {
            ImGui::Checkbox( "DOF", &_settings.dof );
            ImGui::SameLine();
            ImGui::Checkbox( "Bloom", &_settings.bloom );
            ImGui::SameLine();
            ImGui::Checkbox( "FXAA", &_settings.fxaa );
            ImGui::SameLine();
            ImGui::Checkbox( "Highlights", &_settings.highlights );
            ImGui::Separator();

            ImGui::BeginDisabled( !_settings.dof );
            if( ImGui::Button( "Near  4" ) ) this_t::focus_on( near_target );
            ImGui::SameLine();
            if( ImGui::Button( "Middle  8" ) ) this_t::focus_on( middle_target );
            ImGui::SameLine();
            if( ImGui::Button( "Far  16" ) ) this_t::focus_on( far_target );
            ImGui::SameLine();
            if( ImGui::Checkbox( "Auto cycle", &_settings.auto_cycle ) )
            {
                if( _settings.auto_cycle )
                    this_t::next_focus();
                else
                    this_t::stop_focus();
            }

            ImGui::PushItemWidth( -116.0f );
            constexpr auto flags = ImGuiSliderFlags_AlwaysClamp;
            if( ImGui::SliderFloat(
                    "Focus distance", &_settings.focus_distance, 1.0f, 28.0f, "%.2f", flags ) ||
                ImGui::IsItemActivated() )
                this_t::stop_focus();
            ImGui::SliderFloat(
                "Focus time", &_settings.focus_seconds, 0.1f, 3.0f, "%.2f s", flags );
            ImGui::SliderFloat( "Hold time", &_settings.hold_seconds, 0.0f, 3.0f, "%.2f s", flags );
            ImGui::SliderFloat( "Focus +/-", &_settings.focus_range, 0.0f, 8.0f, "%.2f", flags );
            ImGui::Separator();
            ImGui::Combo( "Bokeh shape", &_settings.bokeh_shape,
                "Circle\0Hexagon\0Octagon\0Diamond\0Oval (2:1)\0" );
            ImGui::SliderFloat( "Aperture", &_settings.aperture, 0.0f, 64.0f, "%.1f", flags );
            ImGui::SliderFloat( "Max blur", &_settings.max_blur, 0.0f, 20.0f, "%.1f px", flags );
            ImGui::PopItemWidth();
            ImGui::EndDisabled();

            if( ImGui::Button( "Reset" ) )
            {
                _settings = settings{};
                _focus = focus_transition{};
            }
        }
        ImGui::End();

        ImGui::SetNextWindowPos( ImVec2( ImGui::GetIO().DisplaySize.x - 16.0f, 16.0f ),
            ImGuiCond_FirstUseEver, ImVec2( 1.0f, 0.0f ) );
        ImGui::SetNextWindowSize( ImVec2( 230, 0 ), ImGuiCond_Once );
        if( ImGui::Begin( "Chrome reflections" ) )
        {
            ImGui::BeginDisabled( !_settings.highlights );
            ImGui::PushItemWidth( -64.0f );
            constexpr auto flags = ImGuiSliderFlags_AlwaysClamp;
            ImGui::SliderInt( "Width", &_settings.glint_width, 1, 31, "%d px", flags );
            ImGui::SliderInt( "Height", &_settings.glint_height, 1, 31, "%d px", flags );

            struct preset
            {
                char_cptr_t name;
                int_t w;
                int_t h;
            };
            constexpr preset presets[] = { { "3 x 3 px", 3, 3 }, { "9 x 9 px", 9, 9 },
                { "21 x 21 px", 21, 21 }, { "27 x 7 px", 27, 7 } };
            char_cptr_t preview = "Custom";
            for( auto const & p : presets )
            {
                if( p.w == _settings.glint_width && p.h == _settings.glint_height )
                    preview = p.name;
            }
            if( ImGui::BeginCombo( "Preset", preview ) )
            {
                for( auto const & p : presets )
                {
                    if( ImGui::Selectable( p.name, preview == p.name ) )
                    {
                        _settings.glint_width = p.w;
                        _settings.glint_height = p.h;
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::PopItemWidth();
            ImGui::Checkbox( "Constant energy", &_settings.constant_energy );
            ImGui::EndDisabled();
        }
        ImGui::End();
        return true;
    }

    void_t on_last_frame( window_id_t const, frontend_t const fe,
        motor::application::app::render_data_in_t ) noexcept override
    {
        _pipe.release_render( fe );
    }

    void_t on_shutdown( void_t ) noexcept override
    {
        _scene.release();
        _highlights.release();
        _glints.release();
        _inputs = nullptr;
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
