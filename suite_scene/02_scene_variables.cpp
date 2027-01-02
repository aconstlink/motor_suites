// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include "scene_geometry.hpp"

#include <motor/platform/global.h>
#include <motor/gfx/camera/generic_camera.h>
#include <motor/math/utility/angle.hpp>

#include <motor/scene/component/graphics/msl_set_component.hpp>
#include <motor/scene/component/graphics/render_settings_component.hpp>
#include <motor/scene/component/trafo3d_component.h>
#include <motor/scene/node/logic_group.h>
#include <motor/scene/node/logic_leaf.h>
#include <motor/scene/visitor/graphics/render_visitor.h>
#include <motor/scene/visitor/trafo_visitor.h>
#include <motor/scene/visitor/variable_update_visitor.hpp>

#include <imgui.h>
#include <array>

using namespace motor::core::types;

namespace
{
namespace graphics = motor::graphics;
namespace scene = motor::scene;

using frontend_t = graphics::gen4::frontend_ptr_t;
using vec3_t = motor::math::vec3f_t;
using trafo_t = motor::math::m3d::trafof_t;

class variables_app : public motor::application::app
{
    scene::logic_group_mtr_t _root = nullptr;
    graphics::geometry_object_t _cube;
    graphics::msl_object_mtr_t _shader = nullptr;

    std::array< motor::gfx::generic_camera_t, 2 > _cameras;
    bool_t _side_view = false;

    void_t init_shader( void_t )
    {
        _shader = motor::shared( graphics::msl_object_t( "scene" ) );
        _shader->add( graphics::msl_api_type::msl_4_0, R"(
            config just_render
            {
                vertex_shader
                {
                    mat4_t proj : projection ;
                    mat4_t view : view ;
                    mat4_t world : world ;

                    in vec3_t pos : position ;
                    in vec3_t nrm : normal ;

                    out vec4_t pos : position ;
                    out vec3_t nrm : normal ;

                    void main()
                    {
                        out.pos = proj * view * world * vec4_t( in.pos * 10.0, 1.0 ) ;
                        out.nrm = normalize( world * vec4_t( in.nrm, 0.0 ) ).xyz ;
                    }
                }

                pixel_shader
                {
                    vec3_t light_dir ;

                    in vec3_t nrm : normal ;
                    out vec4_t color0 : color0 ;

                    void main()
                    {
                        float_t light = dot( normalize( in.nrm ), normalize( light_dir ) ) ;
                        out.color0 = vec4_t( light, light, light, 1.0 ) ;
                    }
                }
            }
        )" );
        _shader->link_geometry( _cube.name() );
    }

    void_t add_cube( vec3_t const & position, vec3_t const & light_dir )
    {
        auto variables = motor::shared( graphics::variable_set_t() );
        variables->data_variable< vec3_t >( "light_dir" )->set( light_dir );
        auto const index = _shader->add_variable_set( motor::move( variables ) );

        auto cube = motor::shared( scene::logic_leaf_t() );
        cube->add_component(
            motor::shared( scene::trafo3d_component_t( trafo_t::translation( position ) ) ) );

        auto material = motor::shared( scene::msl_component_t( motor::share( _shader ), index ) );
        cube->add_component(
            motor::shared( scene::msl_set_component_t( 0, motor::move( material ) ) ) );
        _root->add_child( motor::move( cube ) );
    }

    void_t on_init( void_t ) noexcept override
    {
        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "Scene - Shader bindings";
        create_window( window );

        _cameras[ 0 ].make_perspective_fov( 800.0f, 600.0f,
            motor::math::angle< float_t >::degree_to_radian( 30.0f ), 0.1f, 500.0f );
        _cameras[ 0 ].look_at(
            vec3_t( 0.0f, 0.0f, -400.0f ), vec3_t( 0.0f, 1.0f, 0.0f ), vec3_t( 0.0f ) );

        _cameras[ 1 ].make_perspective_fov( 800.0f, 600.0f,
            motor::math::angle< float_t >::degree_to_radian( 90.0f ), 1.0f, 500.0f );
        _cameras[ 1 ].look_at(
            vec3_t( -50.0f, 20.0f, -100.0f ), vec3_t( 0.0f, 1.0f, 0.0f ), vec3_t( 0.0f ) );

        _cube = scene_geometry::make_cube();
        init_shader();

        graphics::render_state_sets_t settings;
        settings.depth_s.do_change = true;
        settings.depth_s.ss.do_activate = true;
        settings.clear_s.do_change = true;
        settings.clear_s.ss.do_activate = true;
        settings.clear_s.ss.do_color_clear = true;
        settings.clear_s.ss.do_depth_clear = true;
        settings.clear_s.ss.clear_color = motor::math::vec4f_t( 0.5f, 0.9f, 0.5f, 1.0f );

        auto state = motor::shared( graphics::state_object_t( "scene_state" ) );
        state->add_render_state_set( settings );

        _root = motor::shared( scene::logic_group_t() );
        _root->add_component(
            motor::shared( scene::render_settings_component_t( motor::move( state ) ) ) );

        // The visitors compose the parent and child transforms and bind the active camera.
        trafo_t const parent(
            vec3_t( 1.0f ), vec3_t( 0.5f, 0.4f, 0.0f ), vec3_t( 0.0f, 20.0f, 0.0f ) );
        _root->add_component( motor::shared( scene::trafo3d_component_t( parent ) ) );

        add_cube( vec3_t( -50.0f, -20.0f, 0.0f ), vec3_t( 1.0f, 1.0f, -0.5f ) );
        add_cube( vec3_t( 50.0f, 0.0f, 0.0f ), vec3_t( -0.5f, 0.3f, -1.0f ) );
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t events ) noexcept override
    {
        if( events.close_changed )
        {
            close();
        }

        if( events.resize_changed && events.resize_msg.w > 0 && events.resize_msg.h > 0 )
        {
            for( auto & camera : _cameras )
            {
                camera.set_sensor_dims(
                    float_t( events.resize_msg.w ), float_t( events.resize_msg.h ) );
                camera.perspective_fov();
            }
        }
    }

    void_t on_graphics( graphics_data_in_t ) noexcept override
    {
        scene::node_t::traverser tree( _root );
        scene::variable_update_visitor_t variables;
        tree.apply( &variables );

        scene::trafo_visitor_t transforms;
        tree.apply( &transforms );
    }

    void_t on_first_frame(
        window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        fe->configure< graphics::geometry_object_t >( &_cube );
        fe->configure< graphics::msl_object_t >( _shader );
    }

    void_t on_render( window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        scene::render_visitor_t render( fe, &_cameras[ _side_view ? 1 : 0 ] );
        scene::node_t::traverser( _root ).apply( &render );
    }

    bool_t on_tool( window_id_t const, tool_data_ref_t ) noexcept override
    {
        if( ImGui::Begin( "Camera" ) )
        {
            ImGui::Checkbox( "Side view", &_side_view );

            auto & camera = _cameras[ _side_view ? 1 : 0 ];
            auto const position = camera.get_position();
            float_t xy[] = { position.x(), position.y() };
            if( ImGui::SliderFloat2( "Position", xy, -100.0f, 100.0f ) )
            {
                camera.translate_to( vec3_t( xy[ 0 ], xy[ 1 ], position.z() ) );
            }
        }
        ImGui::End();
        return true;
    }

    void_t on_shutdown( void_t ) noexcept override
    {
        motor::release( motor::move( _root ) );
        motor::release( motor::move( _shader ) );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< variables_app >();
}
