// SPDX-FileCopyrightText: 2026 Alex Link
// SPDX-License-Identifier: MIT

#include <motor/platform/global.h>

#include <motor/concurrent/global.h>
#include <motor/format/global.h>
#include <motor/format/future_items.hpp>
#include <motor/gfx/manager/msl_manager.h>

#include <motor/scene/component/name_component.hpp>
#include <motor/scene/component/graphics/render_settings_component.hpp>
#include <motor/scene/visitor/graphics/add_msl_to_set_visitor.hpp>
#include <motor/scene/visitor/graphics/render_visitor.h>
#include <motor/scene/visitor/trafo_visitor.h>
#include <motor/scene/visitor/variable_update_visitor.hpp>

#include <motor/tool/imgui/canvas_2d.h>
#include <motor/tool/imgui/graph_viewer.h>
#include <motor/tool/imgui/graph_view_wire.h>
#include <motor/tool/imgui/timeline.h>
#include <motor/tool/imgui/player_controller.h>
#include <algorithm>

using namespace motor::core::types;

namespace
{
class test_app : public motor::application::app
{
    motor_this_typedefs( test_app );

    struct imported_object
    {
        motor::scene::node_mtr_t root = nullptr;
        motor::vector< motor::format::scene_item::camera_item > cameras;
        motor::wire::time_node_mtr_t start = nullptr;
        motor::wire::funk_node_mtr_t merge = nullptr;
        motor::format::scene_item::animations_t animations;
    };
    imported_object _object;

    // Set 0 belongs to the imported materials.
    static constexpr size_t red_pass = 1;
    motor::io::database_mtr_t _db = nullptr;
    motor::gfx::msl_manager_mtr_t _mslm = nullptr;

    size_t _camera_id = 0;
    size_t _cur_time = 0;
    size_t _end_time = 0;
    bool_t _loop = true;
    bool_t _pose_dirty = true;
    motor::concurrent::sync_object_t _pose_ready;

    using player_state = motor::tool::player_controller_t::player_state;
    motor::tool::timeline_t tl{ "Scene time" };
    motor::tool::player_controller_t _pc;

    void_t solo( size_t const id ) noexcept
    {
        for( size_t i = 0; i < _object.animations.size(); ++i )
            _object.animations[ i ].weight->set_and_exchange( i == id ? 1.0f : 0.0f );
        _pose_dirty = true;
    }

    bool_t import( motor::io::location_in_t loc )
    {
        auto * mod_reg = motor::format::global::register_default_modules(
            motor::shared( motor::format::module_registry_t(), "mod registry" ) );
        auto * item = mod_reg->import_from( loc, _db ).get();
        motor::release( motor::move( mod_reg ) );

        if( auto * scene = dynamic_cast< motor::format::scene_item_ptr_t >( item ) )
        {
            _object.root = motor::move( scene->root );
            _object.start = motor::move( scene->start_node );
            _object.merge = motor::move( scene->merger_node );
            _object.animations = std::move( scene->animations );
            _object.cameras = std::move( scene->cameras );
            _end_time = size_t( scene->keyframe_time_max );
            for( auto & c : _object.cameras )
            {
                if( auto * name = c.node->borrow_component< motor::scene::name_component_t >() )
                    if( !name->get_name().empty() ) c.camera_name = name->get_name();
            }
        }
        motor::format::release( motor::move( item ) );
        return _object.root && !_object.cameras.empty();
    }

    void_t init_render_states()
    {
        motor::graphics::render_state_sets_t rss;
        rss.depth_s.do_change = true;
        rss.depth_s.ss.do_activate = true;
        rss.depth_s.ss.do_depth_write = true;
        rss.polygon_s.do_change = true;
        rss.polygon_s.ss.do_activate = true;
        rss.polygon_s.ss.fm = motor::graphics::fill_mode::fill;
        rss.polygon_s.ss.ff = motor::graphics::front_face::counter_clock_wise;
        rss.polygon_s.ss.cm = motor::graphics::cull_mode::back;
        rss.clear_s.do_change = true;
        rss.clear_s.ss.clear_color = motor::math::vec4f_t( 0.08f, 0.09f, 0.11f, 1.0f );
        rss.clear_s.ss.do_activate = true;
        rss.clear_s.ss.do_color_clear = true;
        rss.clear_s.ss.do_depth_clear = true;

        motor::graphics::state_object_t so( "root_render_states" );
        so.add_render_state_set( rss );
        _object.root->add_component( motor::shared(
            motor::scene::render_settings_component_t( motor::shared( std::move( so ) ) ) ) );
    }

    void_t on_init() noexcept override
    {
        motor::application::window_info_t wi;
        wi.window_name = "Animation";
        wi.x = 100;
        wi.y = 100;
        wi.w = 1280;
        wi.h = 720;
        wi.gen = motor::application::graphics_generation::gen4_gl4;
        send_window_message( create_window( wi ), []( window_view & wnd )
        {
            wnd.send_message( motor::application::show_message( { true } ) );
            wnd.send_message( motor::application::vsync_message_t( { true } ) );
        } );

        _db = motor::shared(
            motor::io::database( motor::io::path_t( DATAPATH ), "./working", "data" ) );

        motor::string_t const prefix = "01_animation.";
        if( !this_t::import( motor::io::location_t( prefix + "scene.gltf" ) ) )
        {
            motor::log::global_t::error( "01_animation: could not load scene.gltf with a camera." );
            close();
            return;
        }
        this_t::init_render_states();

        if( !_object.animations.empty() )
        {
            this_t::solo( 0 );
            _object.merge->set_funk( [ this ]( motor::wire::funk_node_ptr_t )
            {
                _pose_ready.set_and_signal();
            } );
        }

        _mslm = motor::shared( motor::gfx::msl_manager_t( motor::share( _db ) ) );
        _mslm->register_funk( [ this ]( motor::string_in_t, motor::graphics::msl_object_mtr_t msl )
        {
            motor::scene::add_msl_to_set_visitor_t v( red_pass, motor::share( msl ) );
            motor::scene::node_t::traverser( _object.root ).apply( &v );
        } );
        _mslm->add( "just_red", motor::io::location_t( prefix + "shaders.just_red.msl" ) );
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t sv ) noexcept override
    {
        if( sv.close_changed ) close();
        if( sv.resize_changed && sv.resize_msg.w && sv.resize_msg.h )
        {
            float_t const w = float_t( sv.resize_msg.w );
            float_t const h = float_t( sv.resize_msg.h );
            for( auto const & c : _object.cameras )
            {
                if( c.cam->is_orthographic() )
                {
                    float_t const height = c.cam->get_dims().y();
                    c.cam->set_sensor_dims( height * w / h, height );
                    c.cam->orthographic();
                }
                else
                {
                    c.cam->set_sensor_dims( w, h );
                    c.cam->perspective_fov();
                }
            }
        }
    }

    void_t on_update( update_data_in_t ud ) noexcept override
    {
        if( !_mslm ) return;
        _mslm->on_update();

        if( _pc.get_state() == player_state::play && _end_time > 0 )
        {
            _cur_time += ud.milli_dt;
            if( _cur_time >= _end_time )
            {
                if( _loop ) _cur_time %= _end_time;
                else
                {
                    _cur_time = _end_time;
                    _pc.set_pause();
                }
            }
            _pose_dirty = true;
        }

        // A clip's mode can also be pushed by another slot while playback is paused.
        if( !_pose_dirty )
        {
            _pose_dirty = std::any_of( _object.animations.begin(), _object.animations.end(),
                []( auto const & clip ) { return clip.node->borrow_mix_mode_is()->has_changed(); } );
        }

        // The imported merger runs after all mixers, before we need the local poses.
        if( _pose_dirty && !_object.animations.empty() )
        {
            _object.start->borrow_time_is()->set_value( float_t( _cur_time ) / 1000.0f );
            _pose_ready.reset();
            motor::concurrent::global_t::schedule(
                _object.start->get_task(), motor::concurrent::schedule_type::pool );
            _pose_ready.wait();
            _pose_dirty = false;
        }

        motor::scene::trafo_visitor_t v;
        motor::scene::node_t::traverser( _object.root ).apply( &v );
    }

    void_t on_graphics( graphics_data_in_t ) noexcept override
    {
        if( !_object.root ) return;
        motor::scene::variable_update_visitor_t v;
        motor::scene::node_t::traverser( _object.root ).apply( &v );
    }

    void_t on_render( window_id_t const, motor::graphics::gen4::frontend_ptr_t fe,
        render_data_in_t ) noexcept override
    {
        if( !_mslm ) return;
        _mslm->on_render( fe );

        motor::scene::render_visitor_t v( red_pass, fe, _object.cameras[ _camera_id ].cam );
        motor::scene::node_t::traverser( _object.root ).apply( &v );
    }

    void_t on_frame_done() noexcept override
    {
        if( _mslm ) _mslm->on_frame_done();
    }

    void_t on_last_frame( window_id_t const, motor::graphics::gen4::frontend_ptr_t fe,
        render_data_in_t ) noexcept override
    {
        if( _mslm ) _mslm->on_render_release( fe );
    }

    void_t camera_ui() noexcept
    {
        auto const & cameras = _object.cameras;
        auto const label = [ & ]( size_t const i )
        {
            return motor::to_string( i + 1 ) + ". " + cameras[ i ].camera_name;
        };
        ImGui::SetNextItemWidth( -1.0f );
        if( ImGui::BeginCombo( "##Camera", label( _camera_id ).c_str() ) )
        {
            for( size_t i = 0; i < cameras.size(); ++i )
            {
                bool_t const selected = i == _camera_id;
                if( ImGui::Selectable( label( i ).c_str(), selected ) ) _camera_id = i;
                if( selected ) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
    }

    void_t clips_ui() noexcept
    {
        using mix_mode = motor::scene::animation_mix_mode;
        if( !ImGui::BeginTable( "Clips", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp ) )
            return;

        ImGui::TableSetupColumn( "Clip", ImGuiTableColumnFlags_WidthStretch, 1.0f );
        ImGui::TableSetupColumn( "Weight", ImGuiTableColumnFlags_WidthStretch, 1.2f );
        ImGui::TableSetupColumn( "Range (s)", ImGuiTableColumnFlags_WidthFixed );
        auto const & style = ImGui::GetStyle();
        float_t const mode_width = ImGui::CalcTextSize( "Blend" ).x + ImGui::CalcTextSize( "Additive" ).x
            + 2.0f * ( ImGui::GetFrameHeight() + style.ItemInnerSpacing.x ) + style.ItemSpacing.x;
        ImGui::TableSetupColumn( "Mix mode", ImGuiTableColumnFlags_WidthFixed, mode_width );
        ImGui::TableHeadersRow();
        for( size_t i = 0; i < _object.animations.size(); ++i )
        {
            auto const & clip = _object.animations[ i ];
            ImGui::PushID( int( i ) );
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex( 0 );
            ImGui::AlignTextToFramePadding();
            if( ImGui::Selectable( clip.name.c_str(), clip.weight->get_value() > 0.0f ) )
                this_t::solo( i );
            if( ImGui::IsItemHovered() ) ImGui::SetTooltip( "Solo: %s", clip.name.c_str() );

            ImGui::TableSetColumnIndex( 1 );
            float_t weight = clip.weight->get_value();
            ImGui::SetNextItemWidth( -1.0f );
            if( ImGui::SliderFloat( "##Weight", &weight, 0.0f, 1.0f, "%.2f",
                    ImGuiSliderFlags_AlwaysClamp ) )
            {
                clip.weight->set_and_exchange( weight );
                _pose_dirty = true;
            }

            ImGui::TableSetColumnIndex( 2 );
            auto const range = clip.node->get_time_range();
            ImGui::Text( "%.2f - %.2f", range.x() / 1000.0, range.y() / 1000.0 );

            ImGui::TableSetColumnIndex( 3 );
            auto * mode_is = clip.node->borrow_mix_mode_is();
            auto const mode = mode_is->get_value();
            if( ImGui::RadioButton( "Blend", mode == mix_mode::blend ) && mode != mix_mode::blend )
                mode_is->set_value( mix_mode::blend );
            ImGui::SameLine();
            if( ImGui::RadioButton( "Additive", mode == mix_mode::additive ) && mode != mix_mode::additive )
                mode_is->set_value( mix_mode::additive );
            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    void_t playback_ui() noexcept
    {
        motor::tool::time_info_t ti{ _end_time, _cur_time };
        if( tl.begin( ti ) ) tl.end();

        size_t time = std::min( _end_time, ti.cur_milli );
        auto const command = _pc.do_tool( "player controller" );
        if( command == player_state::stop || ( command == player_state::play && time == _end_time ) )
            time = 0;
        if( time != _cur_time )
        {
            _cur_time = time;
            _pose_dirty = true;
        }
        ImGui::SameLine();
        ImGui::Checkbox( "Loop", &_loop );
        ImGui::SameLine();
        if( ImGui::Button( "Rest pose" ) ) this_t::solo( _object.animations.size() );
    }

    bool_t on_tool( window_id_t const, tool_data_ref_t ) noexcept override
    {
        if( _object.cameras.empty() ) return false;
        // The timeline keeps its three timestamps, zoom and lock controls on one line.
        float_t const min_width = ImGui::CalcTextSize( "00:00:000  00:00:000  00:00:000  Zoom  lock" ).x
            + 100.0f + ImGui::GetFrameHeight();
        ImGui::SetNextWindowPos( ImVec2( 12, 12 ), ImGuiCond_FirstUseEver );
        ImGui::SetNextWindowSizeConstraints( ImVec2( min_width, 0 ), ImVec2( FLT_MAX, FLT_MAX ) );
        ImGui::SetNextWindowSize( ImVec2( 530, 0 ), ImGuiCond_FirstUseEver );
        if( ImGui::Begin( "Animation" ) )
        {
            ImGui::SeparatorText( "Scene camera" );
            this_t::camera_ui();
            ImGui::SeparatorText( "Animation clips" );
            if( _object.animations.empty() ) ImGui::TextDisabled( "No animation clips" );
            else
            {
                this_t::clips_ui();
                ImGui::SeparatorText( "Playback" );
                this_t::playback_ui();
            }
        }
        ImGui::End();
        return true;
    }

    void_t on_shutdown() noexcept override
    {
        motor::release( motor::move( _mslm ) );
        motor::wire::release( motor::move( _object.start ) );
        motor::wire::release( motor::move( _object.merge ) );
        for( auto & clip : _object.animations )
        {
            motor::wire::release( motor::move( clip.node ) );
            motor::wire::release( motor::move( clip.weight ) );
        }
        for( auto & c : _object.cameras )
        {
            motor::release( motor::move( c.cam ) );
            motor::release( motor::move( c.node ) );
        }
        motor::release( motor::move( _object.root ) );
        motor::release( motor::move( _db ) );
    }
};
} // namespace

int main()
{
    return motor::platform::global_t::create_and_exec< test_app >();
}
