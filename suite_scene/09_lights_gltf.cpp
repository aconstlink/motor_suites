// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include "scene_animation.hpp"
#include <motor/platform/global.h>
#include <motor/format/future_items.hpp>
#include <motor/format/global.h>
#include <motor/gfx/manager/msl_manager.h>
#include <motor/log/global.h>
#include <motor/std/vector>
#include <motor/wire/release.hpp>

#include <motor/scene/component/name_component.hpp>
#include <motor/scene/visitor/graphics/add_msl_to_set_visitor.hpp>
#include <motor/scene/visitor/graphics/render_visitor.h>
#include <motor/scene/visitor/trafo_visitor.h>
#include <motor/scene/visitor/variable_update_visitor.hpp>

#include <motor/scene/component/light_component.hpp>
#include <motor/scene/visitor/graphics/light_pass_render_visitor.h>
#include <motor/scene/visitor/light_collector_visitor.hpp>

#include <imgui.h>

using namespace motor::core::types;

namespace
{
class test_app : public motor::application::app
{
    static constexpr size_t base_pass = 0;
    static constexpr size_t light_pass = 1;

    motor::graphics::state_object_t _base{ "Base color" };
    motor::graphics::state_object_t _light{ "Additive lighting" };

    motor::format::scene_item_mtr_t _scene = nullptr;
    motor::gfx::msl_manager_mtr_t _shaders = nullptr;

    // The imported scene owns its camera and lights.
    motor::vector< motor::gfx::light_mtr_t > _lights;
    int_t _active_lights = 0;

    size_t _time_ms = 0;
    size_t _duration_ms = 0;
    motor::concurrent::sync_object_t _pose_ready;

    bool_t load_scene( motor::io::database_mtr_t const db )
    {
        auto * registry = motor::format::global::register_default_modules(
            motor::shared( motor::format::module_registry_t() ) );
        motor::io::location_t const asset( "gltf.LightsBlender.Lights.gltf" );
        auto * item = registry->import_from( asset, db ).get();
        motor::release( motor::move( registry ) );

        _scene = dynamic_cast< motor::format::scene_item_ptr_t >( item );
        if( !_scene )
        {
            motor::format::release( motor::move( item ) );
            return false;
        }

        if( !_scene->root || _scene->cameras.empty() || !_scene->cameras.front().cam )
        {
            return false;
        }

        // Light transforms change in place. The set of lights stays fixed for this asset.
        motor::scene::light_collector_visitor_t collect;
        motor::scene::node_t::traverser( _scene->root ).apply( &collect );
        collect.for_each_light( [ this ]( size_t const, motor::gfx::light_mtr_t const light )
        {
            _lights.push_back( light );
            return true;
        } );
        _active_lights = int_t( _lights.size() );

        if( !_scene->animations.empty() && _scene->start_node && _scene->merger_node )
        {
            _duration_ms = size_t( _scene->keyframe_time_max );
            _scene->merger_node->set_funk(
                [ this ]( motor::wire::funk_node_ptr_t const ) { _pose_ready.set_and_signal(); } );
        }

        return !_lights.empty();
    }

    void_t init_states( void_t )
    {
        motor::graphics::render_state_sets_t base;
        base.depth_s.do_change = true;
        base.depth_s.ss.do_activate = true;
        base.depth_s.ss.do_depth_write = true;
        base.polygon_s.do_change = true;
        base.polygon_s.ss.do_activate = true;
        base.polygon_s.ss.ff = motor::graphics::front_face::counter_clock_wise;
        base.polygon_s.ss.cm = motor::graphics::cull_mode::back;

        base.clear_s.do_change = true;
        base.clear_s.ss.do_activate = true;
        base.clear_s.ss.do_color_clear = true;
        base.clear_s.ss.do_depth_clear = true;
        base.clear_s.ss.clear_color = motor::math::vec4f_t( 0.08f, 0.09f, 0.11f, 1.0f );
        _base.add_render_state_set( base );

        // Preserve the depth buffer from the base pass for every light.
        motor::graphics::render_state_sets_t light;
        light.depth_s.do_change = true;
        light.depth_s.ss.do_activate = true;
        light.depth_s.ss.do_depth_write = false;
        light.depth_s.ss.compare_funk = motor::graphics::depth_compare::less_equal;

        light.blend_s.do_change = true;
        light.blend_s.ss.do_activate = true;
        light.blend_s.ss.blend_func = motor::graphics::blend_function::add;
        light.blend_s.ss.src_blend_factor = motor::graphics::blend_factor::src_alpha;
        light.blend_s.ss.dst_blend_factor = motor::graphics::blend_factor::one;
        _light.add_render_state_set( light );
    }

    void_t init_light_shader( void_t )
    {
        motor::string_t const light_shader = R"(
            config light_pass
            {
                vertex_shader
                {
                    mat4_t proj : projection ;
                    mat4_t view : view ;
                    mat4_t world : world ;

                    vec3_t light_pos : light_position ;
                    vec3_t light_dir : light_direction ;
                    bool_t is_point_light(true) ;

                    in vec3_t pos : position ;
                    in vec3_t nrm : normal ;
                    out vec4_t pos : position ;
                    out vec3_t nrm : normal ;
                    out vec3_t to_light ;

                    void main()
                    {
                        vec4_t world_pos = world * vec4_t( in.pos, 1.0 ) ;
                        out.pos = proj * view * world * vec4_t( in.pos, 1.0 ) ;
                        out.nrm = (world * vec4_t( in.nrm, 0.0 )).xyz ;

                        if( is_point_light ) out.to_light = light_pos - world_pos.xyz ;
                        else out.to_light = -light_dir ;
                    }
                }

                pixel_shader
                {
                    in vec3_t nrm : normal ;
                    in vec3_t to_light ;
                    out vec4_t color0 : color0 ;

                    void main()
                    {
                        float_t light = max( 0.0, dot( normalize( in.nrm ), normalize( in.to_light ) ) ) ;
                        out.color0 = vec4_t( light, light, light, light ) ;
                    }
                }
            })";

        // The glTF importer already supplies the material in set zero.
        _shaders->register_funk(
            [ this ]( motor::string_in_t, motor::graphics::msl_object_mtr_t const msl )
        {
            motor::scene::add_msl_to_set_visitor_t add_light( light_pass, motor::share( msl ) );
            motor::scene::node_t::traverser( _scene->root ).apply( &add_light );
        } );
        _shaders->add( "light_pass", light_shader );
    }

    void_t on_init( void_t ) noexcept override
    {
        motor::io::database_mtr_t db = motor::shared(
            motor::io::database_t( motor::io::path_t( DATAPATH ), "./working", "data" ) );

        if( !load_scene( db ) )
        {
            motor::log::global_t::error(
                "Expected a camera and lights in LightsBlender/Lights.gltf." );
            motor::release( motor::move( db ) );
            close();
            return;
        }

        _shaders = motor::shared( motor::gfx::msl_manager_t( motor::move( db ) ) );
        init_states();
        init_light_shader();

        motor::application::window_info_t wi;
        wi.window_name = "Lights from glTF";
        wi.w = 1024;
        wi.h = 576;
        wi.gen = motor::application::graphics_generation::gen4_auto;

        send_window_message( create_window( wi ), []( window_view & window )
        {
            window.send_message( motor::application::show_message( { true } ) );
            window.send_message( motor::application::vsync_message_t( { true } ) );
        } );
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t sv ) noexcept override
    {
        if( sv.close_changed )
        {
            close();
        }

        if( sv.resize_changed && sv.resize_msg.w && sv.resize_msg.h )
        {
            float_t const w = float_t( sv.resize_msg.w );
            float_t const h = float_t( sv.resize_msg.h );

            auto * const camera = _scene->cameras.front().cam;
            camera->set_sensor_dims( w, h );
            camera->perspective_fov();
        }
    }

    void_t on_update( update_data_in_t data ) noexcept override
    {
        if( !_shaders )
        {
            return;
        }
        _shaders->on_update();

        // Wait for the animated cube before reading the scene's transform slots.
        if( _duration_ms > 0 )
        {
            _time_ms = ( _time_ms + data.milli_dt ) % _duration_ms;
            _scene->start_node->borrow_time_is()->set_value( float_t( _time_ms ) / 1000.0f );
            scene_animation::evaluate_pose( _scene->start_node, _scene->merger_node, _pose_ready );
        }

        motor::scene::variable_update_visitor_t variables;
        motor::scene::node_t::traverser( _scene->root ).apply( &variables );

        motor::scene::trafo_visitor_t transforms;
        motor::scene::node_t::traverser( _scene->root ).apply( &transforms );
    }

    void_t on_first_frame( window_id_t const, motor::graphics::gen4::frontend_ptr_t const fe,
        render_data_in_t ) noexcept override
    {
        fe->configure< motor::graphics::state_object_t >( &_base );
        fe->configure< motor::graphics::state_object_t >( &_light );

        _shaders->on_render_init( fe );
    }

    void_t on_render( window_id_t const, motor::graphics::gen4::frontend_ptr_t const fe,
        render_data_in_t ) noexcept override
    {
        _shaders->on_render( fe );

        auto * const camera = _scene->cameras.front().cam;
        motor::scene::node_t::traverser scene( _scene->root );

        // Apply the clearing state exactly once, outside the repeated traversals.
        fe->push( &_base );
        motor::scene::render_visitor_t base( base_pass, 0, fe, camera );
        scene.apply( &base );

        fe->push( &_light );
        for( int_t i = 0; i < _active_lights; ++i )
        {
            size_t const index = size_t( i );
            motor::scene::light_pass_render_visitor_t pass(
                light_pass, index + 1, fe, camera, _lights[ index ] );
            scene.apply( &pass );
        }
        fe->pop( motor::graphics::gen4::backend::pop_type::render_state );
        fe->pop( motor::graphics::gen4::backend::pop_type::render_state );
    }

    bool_t on_tool( window_id_t const, tool_data_ref_t ) noexcept override
    {
        if( ImGui::Begin( "Imported lights" ) )
        {
            ImGui::Text( "Lights in scene: %zu", _lights.size() );
            ImGui::SliderInt( "Active lights", &_active_lights, 0, int_t( _lights.size() ), "%d",
                ImGuiSliderFlags_AlwaysClamp );
        }
        ImGui::End();
        return true;
    }

    void_t on_frame_done( void_t ) noexcept override
    {
        if( _shaders )
        {
            _shaders->on_frame_done();
        }
    }

    void_t on_last_frame( window_id_t const, motor::graphics::gen4::frontend_ptr_t const fe,
        render_data_in_t ) noexcept override
    {
        _shaders->on_render_release( fe );

        fe->release< motor::graphics::state_object_t >( &_light );
        fe->release< motor::graphics::state_object_t >( &_base );
    }

    void_t on_shutdown( void_t ) noexcept override
    {
        motor::release( motor::move( _shaders ) );
        _lights.clear();

        if( _scene )
        {
            motor::wire::release( motor::move( _scene->start_node ) );
            motor::wire::release( motor::move( _scene->merger_node ) );

            for( auto & clip : _scene->animations )
            {
                motor::wire::release( motor::move( clip.node ) );
                motor::wire::release( motor::move( clip.weight ) );
            }

            motor::format::release( motor::move( _scene ) );
        }
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< test_app >();
}
