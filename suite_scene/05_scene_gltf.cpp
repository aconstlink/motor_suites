// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include "scene_animation.hpp"
#include <motor/format/future_items.hpp>
#include <motor/format/global.h>
#include <motor/gfx/camera/generic_camera.h>
#include <motor/io/database.h>
#include <motor/log/global.h>
#include <motor/math/utility/angle.hpp>
#include <motor/platform/global.h>

#include <motor/scene/component/graphics/render_settings_component.hpp>
#include <motor/scene/component/name_component.hpp>
#include <motor/scene/component/trafo3d_component.h>
#include <motor/scene/visitor/graphics/render_visitor.h>
#include <motor/scene/visitor/trafo_visitor.h>
#include <motor/scene/visitor/variable_update_visitor.hpp>
#include <motor/wire/release.hpp>

#include <imgui.h>

using namespace motor::core::types;

namespace
{
class gltf_app : public motor::application::app
{
    motor::format::scene_item_mtr_t _scene = nullptr;
    motor::concurrent::sync_object_t _pose_ready;
    size_t _time_ms = 0;

    motor::gfx::generic_camera_t _free_camera;
    size_t _camera_id = 0;
    float_t _scale = 1.0f;

    void_t release_scene( void_t ) noexcept
    {
        if( !_scene ) return;

        motor::wire::release( motor::move( _scene->start_node ) );
        motor::wire::release( motor::move( _scene->merger_node ) );

        for( auto & clip : _scene->animations )
        {
            motor::wire::release( motor::move( clip.node ) );
            motor::wire::release( motor::move( clip.weight ) );
        }

        // The imported item still owns the root and all camera references.
        motor::format::release( motor::move( _scene ) );
    }

    bool_t load_scene( void_t )
    {
        motor::io::database_t db( motor::io::path_t( DATAPATH ), "./working", "data" );
        auto * registry = motor::format::global::register_default_modules(
            motor::shared( motor::format::module_registry_t() ) );

        motor::io::location_t const path( "gltf.some_tests.camera_on_path_and_lookat.gltf" );
        auto * item = registry->import_from( path, &db ).get();
        motor::release( motor::move( registry ) );

        _scene = dynamic_cast< motor::format::scene_item_ptr_t >( item );
        if( !_scene )
        {
            motor::format::release( motor::move( item ) );
            return false;
        }

        if( !_scene->root || !_scene->start_node || !_scene->merger_node ||
            _scene->cameras.empty() || _scene->animations.empty() || !_scene->keyframe_time_max )
        {
            release_scene();
            return false;
        }

        // Node names identify the camera rigs in the exported scene.
        for( auto & camera : _scene->cameras )
        {
            auto * const name = camera.node->borrow_component< motor::scene::name_component_t >();
            if( name && !name->get_name().empty() ) camera.camera_name = name->get_name();
        }

        _scene->merger_node->set_funk(
            [ this ]( motor::wire::funk_node_ptr_t const ) { _pose_ready.set_and_signal(); } );

        _scene->root->add_component( motor::shared( motor::scene::trafo3d_component_t() ) );
        return true;
    }

    void_t init_render_states( void_t )
    {
        motor::graphics::render_state_sets_t state;
        state.depth_s.do_change = true;
        state.depth_s.ss.do_activate = true;
        state.depth_s.ss.do_depth_write = true;
        state.polygon_s.do_change = true;
        state.polygon_s.ss.do_activate = true;
        state.polygon_s.ss.ff = motor::graphics::front_face::counter_clock_wise;
        state.polygon_s.ss.cm = motor::graphics::cull_mode::back;
        state.clear_s.do_change = true;
        state.clear_s.ss.do_activate = true;
        state.clear_s.ss.do_color_clear = true;
        state.clear_s.ss.do_depth_clear = true;
        state.clear_s.ss.clear_color = motor::math::vec4f_t( 0.5f, 0.9f, 0.5f, 1.0f );

        motor::graphics::state_object_t settings( "gltf_states" );
        settings.add_render_state_set( state );

        _scene->root->add_component( motor::shared(
            motor::scene::render_settings_component_t( motor::shared( std::move( settings ) ) ) ) );
    }

    void_t resize_cameras( float_t const width, float_t const height )
    {
        _free_camera.set_sensor_dims( width, height );
        _free_camera.perspective_fov();

        for( auto const & camera : _scene->cameras )
        {
            camera.cam->set_sensor_dims( width, height );
            camera.cam->perspective_fov();
        }
    }

    void_t on_init( void_t ) noexcept override
    {
        if( !load_scene() )
        {
            motor::log::global_t::error( "05_scene_gltf could not load "
                                         "camera_on_path_and_lookat.gltf with animated cameras." );
            close();
            return;
        }
        init_render_states();

        motor::application::window_info_t wi;
        wi.window_name = "glTF scene cameras";
        wi.w = 960;
        wi.h = 540;
        wi.gen = motor::application::graphics_generation::gen4_auto;

        _free_camera.make_perspective_fov( float_t( wi.w ), float_t( wi.h ),
            motor::math::angle< float_t >::degree_to_radian( 45.0f ), 0.1f, 1000.0f );
        _free_camera.look_at( motor::math::vec3f_t( 0.0f, 0.0f, 50.0f ),
            motor::math::vec3f_t( 0.0f, 1.0f, 0.0f ), motor::math::vec3f_t( 0.0f ) );
        resize_cameras( float_t( wi.w ), float_t( wi.h ) );

        send_window_message( create_window( wi ), []( window_view & window )
        {
            window.send_message( motor::application::show_message( { true } ) );
            window.send_message( motor::application::vsync_message_t( { true } ) );
        } );
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t sv ) noexcept override
    {
        if( sv.close_changed ) close();

        if( sv.resize_changed && sv.resize_msg.w && sv.resize_msg.h )
        {
            resize_cameras( float_t( sv.resize_msg.w ), float_t( sv.resize_msg.h ) );
        }
    }

    void_t on_update( update_data_in_t data ) noexcept override
    {
        if( !_scene ) return;

        _time_ms = ( _time_ms + data.milli_dt ) % size_t( _scene->keyframe_time_max );
        _scene->start_node->borrow_time_is()->set_value( float_t( _time_ms ) / 1000.0f );

        // Wait for all animation mixers before reading the imported camera transforms.
        scene_animation::evaluate_pose( _scene->start_node, _scene->merger_node, _pose_ready );

        motor::scene::variable_update_visitor_t variables;
        motor::scene::node_t::traverser( _scene->root ).apply( &variables );

        motor::scene::trafo_visitor_t transforms;
        motor::scene::node_t::traverser( _scene->root ).apply( &transforms );
    }

    void_t on_render( window_id_t const, motor::graphics::gen4::frontend_ptr_t const fe,
        render_data_in_t ) noexcept override
    {
        auto * const camera =
            _camera_id == 0 ? &_free_camera : _scene->cameras[ _camera_id - 1 ].cam;

        motor::scene::render_visitor_t render( 0, fe, camera );
        motor::scene::node_t::traverser( _scene->root ).apply( &render );
    }

    void_t camera_controls( void_t )
    {
        auto const & cameras = _scene->cameras;
        auto const label = [ &cameras ]( size_t const id )
        {
            return id == 0 ? "Free camera" : cameras[ id - 1 ].camera_name.c_str();
        };

        if( ImGui::BeginCombo( "Camera", label( _camera_id ) ) )
        {
            for( size_t i = 0; i <= cameras.size(); ++i )
            {
                bool_t const selected = i == _camera_id;
                if( ImGui::Selectable( label( i ), selected ) ) _camera_id = i;
                if( selected ) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }

        if( _camera_id == 0 )
        {
            auto const pos = _free_camera.get_position();
            float_t xy[] = { pos.x(), pos.y() };
            if( ImGui::SliderFloat2( "Position", xy, -100.0f, 100.0f ) )
            {
                _free_camera.translate_to( motor::math::vec3f_t( xy[ 0 ], xy[ 1 ], pos.z() ) );
            }
        }
    }

    bool_t on_tool( window_id_t const, tool_data_ref_t ) noexcept override
    {
        if( ImGui::Begin( "glTF scene" ) )
        {
            camera_controls();

            if( ImGui::SliderFloat( "Scale", &_scale, 0.1f, 300.0f, "%.2f",
                    ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp ) )
            {
                motor::math::m3d::trafof_t transform;
                transform.set_scale( _scale );
                auto * const root =
                    _scene->root->borrow_component< motor::scene::trafo3d_component_t >();
                root->set_trafo_local( transform );
            }
        }
        ImGui::End();
        return true;
    }

    void_t on_shutdown( void_t ) noexcept override
    {
        release_scene();
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< gltf_app >();
}
