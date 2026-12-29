#include <motor/platform/global.h>

#include <motor/gfx/camera/generic_camera.h>
#include <motor/gfx/primitive/primitive_render_3d.h>
#include <motor/math/utility/angle.hpp>

#include <motor/collide/3d/aabb.hpp>
#include <motor/collide/3d/obb.hpp>
#include <motor/collide/3d/sphere.hpp>
#include <motor/collide/3d/transform.hpp>
#include <motor/collide/3d/hit_test.hpp>
#include <motor/math/primitive/3d/frustum.hpp>
#include <motor/math/primitive/3d/ray.hpp>

#include <cmath>

using namespace motor::core::types;

namespace
{
using vec3_t = motor::math::vec3f_t;
using color_t = motor::math::vec4f_t;
using hit_test_t = motor::collide::c3d::hit_test< float_t >;
using hit_t = motor::collide::hit_test_type;

color_t hit_color( hit_t const hit )
{
    return hit == hit_t::outside ? color_t( 0.2f, 0.9f, 0.55f, 1.0f )
                                 : color_t( 1.0f, 0.25f, 0.15f, 1.0f );
}

class collision_app : public motor::application::app
{
    motor::graphics::state_object_t _state{ "root_render_states" };
    motor::gfx::primitive_render_3d_t _renderer;
    motor::gfx::generic_camera_t _camera;

    enum test_id : int_t
    {
        volumes,
        point_test,
        ray_test,
        frustum_test
    };

    int_t _test = frustum_test;
    int_t _view = 0;
    bool_t _ortho = false;
    float_t _speed = 1.0f;
    float_t _angle = 0.0f;
    float_t _aspect = 1.0f;

    motor::collide::aabb3f_t _box{ vec3_t( 50.0f, 0.0f, 0.0f ), 20.0f };
    motor::collide::sphere3f_t _sphere{ vec3_t( 0.0f, 0.0f, -50.0f ), 20.0f };

    void_t update_projection( void_t )
    {
        if( _ortho )
        {
            _camera.make_orthographic( 260.0f * _aspect, 260.0f, 1.0f, 1000.0f );
        }
        else
        {
            _camera.make_perspective_fov( _aspect, 1.0f,
                motor::math::angle< float_t >::degree_to_radian( 45.0f ), 1.0f, 1000.0f );
        }
    }

    void_t on_init( void_t ) noexcept override
    {
        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "Bounding volumes and intersections";
        create_window( window );

        _renderer.init( "collide" );
        _aspect = float_t( window.w ) / float_t( window.h );
        update_projection();

        motor::graphics::render_state_sets_t state;
        state.depth_s.do_change = true;
        state.depth_s.ss.do_activate = true;
        state.depth_s.ss.do_depth_write = true;

        state.clear_s.do_change = true;
        state.clear_s.ss.do_activate = true;
        state.clear_s.ss.do_color_clear = true;
        state.clear_s.ss.do_depth_clear = true;
        state.clear_s.ss.clear_color = color_t( 0.035f, 0.04f, 0.055f, 1.0f );
        _state.add_render_state_set( state );
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t events ) noexcept override
    {
        if( events.close_changed )
        {
            close();
        }

        auto const & size = events.resize_msg;

        if( events.resize_changed && size.resize && size.w && size.h )
        {
            _aspect = float_t( size.w ) / float_t( size.h );
            update_projection();
        }
    }

    motor::collide::obb3f_t rotating_box( motor::math::vec3f_cref_t center ) const
    {
        auto const yaw = motor::math::quat4f_t( _angle, vec3_t::up );
        auto const pitch = motor::math::quat4f_t( _angle, vec3_t::right );

        return motor::collide::obb3f_t( center, vec3_t( 10.0f ), ( yaw * pitch ).to_matrix() );
    }

    vec3_t moving_point( void_t ) const
    {
        auto const rotation = motor::math::quat4f_t( _angle, vec3_t::up );
        return rotation * vec3_t( 0.0f, std::sin( _angle * 5.0f ), 50.0f );
    }

    motor::math::frustum3f_t make_frustum( motor::math::vec3f_cref_t origin ) const
    {
        motor::gfx::generic_camera_t camera;
        camera.set_dims( 40.0f, 30.0f, 10.0f, 85.0f );

        if( _ortho )
        {
            camera.orthographic();
        }
        else
        {
            camera.perspective_fov( motor::math::angle< float_t >::degree_to_radian( 45.0f ) );
        }

        camera.look_at( origin, vec3_t::up, moving_point() );
        return motor::math::frustum3f_t( camera.get_view_matrix(), camera.get_proj_matrix() );
    }

    void_t draw_volumes( void_t )
    {
        motor::collide::sphere3f_t const sphere( vec3_t( 0.0f, 10.0f, 0.0f ), 12.0f );
        _renderer.draw_wire_sphere(
            sphere.get_center(), sphere.get_radius(), color_t( 0.95f, 0.45f, 0.75f, 1.0f ), 48 );

        // Compare the max/min and center/radius constructors.
        vec3_t const center( -42.0f, 10.0f, -32.0f );
        motor::collide::aabb3f_t const left( center + vec3_t( 10.0f ), center - vec3_t( 10.0f ) );
        motor::collide::aabb3f_t const right( vec3_t( 42.0f, 10.0f, -32.0f ), 10.0f );

        _renderer.draw_wire_cube( left.points(), color_t( 1.0f, 0.48f, 0.32f, 1.0f ) );
        _renderer.draw_wire_cube( right.points(), color_t( 1.0f, 0.78f, 0.28f, 1.0f ) );

        auto const obb = rotating_box( vec3_t( -48.0f, 10.0f, 36.0f ) );
        _renderer.draw_wire_cube( obb.points(), color_t( 0.2f, 0.85f, 0.7f, 1.0f ) );

        // Transform a local box and show its enclosing world-space AABB.
        motor::collide::aabb3f_t const local( vec3_t( 0.0f ), 10.0f );
        motor::math::m3d::trafof_t const transform( vec3_t( 1.0f, 1.0f, 2.0f ),
            vec3_t( 0.0f, _angle, 0.0f ), vec3_t( 36.0f, 10.0f, 36.0f ) );

        auto const world = motor::collide::transform3f_t::from_aabb( local, transform );
        auto const bounds = motor::collide::transform_bounds3f_t::to_aabb( world );

        _renderer.draw_wire_cube( world.points(), color_t( 0.3f, 0.65f, 1.0f, 1.0f ) );
        _renderer.draw_wire_cube( bounds.points(), color_t( 1.0f ) );

        auto const frustum = make_frustum( vec3_t( 0.0f, -50.0f, 0.0f ) );
        _renderer.draw_frustum( frustum, color_t( 0.65f, 0.7f, 0.75f, 1.0f ) );
    }

    void_t draw_marker( motor::math::vec3f_cref_t location )
    {
        auto const rotation = _camera.get_transformation().get_rotation_matrix();
        color_t const color( 1.0f, 0.8f, 0.1f, 1.0f );
        _renderer.draw_circle( rotation, location, 1.5f, color, color, 16 );
    }

    void_t draw_point_test( void_t )
    {
        auto const point = moving_point();
        auto const obb = rotating_box( vec3_t( -50.0f, 0.0f, 0.0f ) );

        auto const box_hit = hit_test_t::hit_test_box_point( _box, point );
        auto const sphere_hit = hit_test_t::hit_test_sphere_point( _sphere, point );
        auto const obb_hit = hit_test_t::hit_test_obb_point( obb, point );

        _renderer.draw_wire_cube( _box.points(), hit_color( box_hit ) );
        _renderer.draw_wire_sphere(
            _sphere.get_center(), _sphere.get_radius(), hit_color( sphere_hit ), 48 );
        _renderer.draw_wire_cube( obb.points(), hit_color( obb_hit ) );
        draw_marker( point );
    }

    void_t draw_ray_test( void_t )
    {
        auto const rotation = motor::math::quat4f_t( _angle, vec3_t::up );
        auto const direction = rotation * vec3_t( 0.0f, 0.05f * std::sin( _angle * 6.0f ), 1.0f );
        motor::math::ray3f_t const ray( vec3_t( 0.0f ), direction );

        _renderer.draw_line( ray.get_origin(), ray.point_at( 100.0f ), color_t( 1.0f ) );

        float_t hit = 0.0f;
        auto const box_hit = hit_test_t::hit_test_box_ray( _box, ray, hit );
        _renderer.draw_wire_cube( _box.points(), hit_color( box_hit ) );

        if( box_hit != hit_t::outside )
        {
            draw_marker( ray.point_at( hit ) );
        }

        auto const sphere_hit = hit_test_t::hit_test_sphere_ray( _sphere, ray, hit );
        _renderer.draw_wire_sphere(
            _sphere.get_center(), _sphere.get_radius(), hit_color( sphere_hit ), 48 );

        if( sphere_hit != hit_t::outside )
        {
            draw_marker( ray.point_at( hit ) );
        }

        auto const obb = rotating_box( vec3_t( -50.0f, 0.0f, 0.0f ) );
        auto const obb_hit = hit_test_t::hit_test_obb_ray( obb, ray, hit );
        _renderer.draw_wire_cube( obb.points(), hit_color( obb_hit ) );

        if( obb_hit != hit_t::outside )
        {
            draw_marker( ray.point_at( hit ) );
        }
    }

    void_t draw_frustum_test( void_t )
    {
        auto const frustum = make_frustum( vec3_t( 0.0f ) );
        auto const hit = hit_test_t::hit_test_frustum_aabb( frustum, _box );

        _renderer.draw_frustum( frustum, color_t( 1.0f ) );
        _renderer.draw_wire_cube( _box.points(), hit_color( hit ) );
    }

    void_t on_graphics( graphics_data_in_t data ) noexcept override
    {
        _angle =
            std::fmod( _angle + data.sec_dt * _speed, motor::math::constants< float_t >::pix2() );

        if( _view == 0 )
        {
            _camera.look_at(
                vec3_t( 80.0f, 105.0f, 170.0f ), vec3_t::up, vec3_t( 0.0f, 10.0f, 0.0f ) );
        }
        else
        {
            _camera.look_at(
                vec3_t( 0.0f, 200.0f, 0.0f ), vec3_t( 0.0f, 0.0f, 1.0f ), vec3_t( 0.0f ) );
        }

        switch( _test )
        {
        case volumes:
            draw_volumes();
            break;
        case point_test:
            draw_point_test();
            break;
        case ray_test:
            draw_ray_test();
            break;
        case frustum_test:
            draw_frustum_test();
            break;
        }

        _renderer.set_view_proj( _camera.mat_view(), _camera.mat_proj() );
        _renderer.prepare_for_rendering();
    }

    void_t on_first_frame( window_id_t const, motor::graphics::gen4::frontend_ptr_t const fe,
        render_data_in_t ) noexcept override
    {
        fe->configure< motor::graphics::state_object_t >( &_state );
        _renderer.configure( fe );
    }

    void_t on_render( window_id_t const, motor::graphics::gen4::frontend_ptr_t const fe,
        render_data_in_t ) noexcept override
    {
        _renderer.prepare_for_rendering( fe );

        fe->push( &_state );
        _renderer.render( fe );
        fe->pop( motor::graphics::gen4::backend::pop_type::render_state );
    }

    bool_t on_tool( window_id_t const, tool_data_ref_t ) noexcept override
    {
        static char_cptr_t const tests[] = {
            "Volumes", "Point / volume", "Ray / volume", "Frustum / volume" };
        static char_cptr_t const views[] = { "Normal", "Above" };

        if( ImGui::Begin( "Intersections" ) )
        {
            ImGui::Combo( "Test", &_test, tests, IM_ARRAYSIZE( tests ) );
            ImGui::SliderFloat( "Speed", &_speed, 0.0f, 2.0f );
            ImGui::Separator();

            ImGui::Combo( "Camera", &_view, views, IM_ARRAYSIZE( views ) );

            if( ImGui::Checkbox( "Orthographic", &_ortho ) )
            {
                update_projection();
            }
        }

        ImGui::End();
        return true;
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< collision_app >();
}
