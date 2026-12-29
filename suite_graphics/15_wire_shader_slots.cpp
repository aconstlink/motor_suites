#include <motor/platform/global.h>

#include <motor/graphics/object/msl_object.h>
#include <motor/graphics/variable/wire_variable_input_bridge.hpp>

#include <motor/geometry/3d/cube.h>
#include <motor/geometry/mesh/flat_tri_mesh.h>
#include <motor/geometry/mesh/tri_mesh.h>
#include <motor/gfx/camera/generic_camera.h>
#include <motor/math/utility/3d/transformation.hpp>
#include <motor/math/utility/angle.hpp>
#include <motor/property/property_sheet.hpp>
#include <motor/tool/imgui/imgui_property.h>
#include <motor/wire/release.hpp>
#include <motor/wire/slot/output_slot.h>

#include "shader_quad.hpp"
#include "shader_source.hpp"

#include <cmath>

using namespace motor::core::types;

namespace
{
namespace gfx = motor::graphics;

class shader_slots_app : public motor::application::app
{
    using vec2_t = motor::math::vec2f_t;
    using vec3_t = motor::math::vec3f_t;
    using vec4_t = motor::math::vec4f_t;
    using matrix_t = motor::math::mat4f_t;
    using matrix_input_t = motor::wire::input_slot< matrix_t >;
    using matrix_output_t = motor::wire::output_slot< matrix_t >;

    gfx::state_object_t _state{ "scene" };
    gfx::geometry_object_t _cube;
    gfx::image_object_t _checker;
    gfx::msl_object_mtr_t _shader = nullptr;
    motor::gfx::generic_camera_t _camera;

    gfx::wire_variable_input_bridge_t _bridge;
    matrix_output_t * _world = nullptr;
    motor::property::property_sheet_t _properties;
    float_t _angle = 0.0f;

    bool_t make_cube( void_t )
    {
        motor::geometry::tri_mesh_t mesh;
        motor::geometry::flat_tri_mesh_t flat;

        if( motor::geometry::cube_t::make( &mesh, {} ) != motor::geometry::ok ||
            mesh.flatten( flat ) != motor::geometry::ok )
        {
            return false;
        }

        struct vertex
        {
            vec3_t position;
            vec2_t uv;
        };

        gfx::vertex_buffer_t vertices;
        vertices.add_layout_element(
            gfx::vertex_attribute::position, gfx::type::tfloat, gfx::type_struct::vec3 );
        vertices.add_layout_element(
            gfx::vertex_attribute::texcoord0, gfx::type::tfloat, gfx::type_struct::vec2 );

        vertices.resize( flat.get_num_vertices() )
            .update< vertex >( [ &flat ]( vertex * const data, size_t const count )
        {
            for( size_t i = 0; i < count; ++i )
            {
                data[ i ] = { flat.get_vertex_position_3d( i ), flat.get_vertex_texcoord( 0, i ) };
            }
        } );

        gfx::index_buffer_t indices;
        indices.set_layout_element( gfx::type::tuint );
        indices.resize( flat.indices.size() )
            .update< uint_t >( [ &flat ]( uint_t * const data, size_t const count )
        {
            for( size_t i = 0; i < count; ++i )
            {
                data[ i ] = flat.indices[ i ];
            }
        } );

        _cube = gfx::geometry_object_t(
            "cube", gfx::primitive_type::triangles, std::move( vertices ), std::move( indices ) );

        return true;
    }

    template < typename T >
    void_t add_control( motor::string_cref_t name, T const & value, T const & low, T const & high )
    {
        using slot_t = motor::wire::input_slot< T >;
        using property_t = motor::property::generic_property< slot_t >;
        using range_t = typename property_t::min_max_t;

        // The property editor and the bridge share a single input slot.
        auto slot = motor::shared( slot_t( value ) );
        property_t property( motor::share( slot ), range_t( low, high ) );

        _properties.add_property( name, std::move( property ) );
        _bridge.borrow_inputs().add( name, motor::move( slot ) );
    }

    void_t bind_inputs( void_t )
    {
        auto & inputs = _bridge.borrow_inputs();

        inputs.add( "view", motor::shared( matrix_input_t( _camera.get_view_matrix() ) ) );
        inputs.add( "proj", motor::shared( matrix_input_t( _camera.get_proj_matrix() ) ) );

        // Connect an animated output to the world matrix.
        _world = motor::shared( matrix_output_t() );
        auto transform = motor::shared( matrix_input_t() );
        _world->connect( motor::share( transform ) );
        inputs.add( "world", motor::move( transform ) );

        using texture_input_t = motor::wire::input_slot< gfx::texture_variable_data >;
        inputs.add( "u_tex", motor::shared( texture_input_t( _checker.name() ) ) );

        add_control( "u_color", vec4_t( 0.2f, 0.8f, 1.0f, 1.0f ), vec4_t( 0.0f ), vec4_t( 1.0f ) );
        add_control( "u_tx_scale", vec2_t( 0.5f ), vec2_t( 0.1f ), vec2_t( 2.0f ) );
        add_control( "u_offset", vec2_t( 0.0f ), vec2_t( 0.0f ), vec2_t( 1.0f ) );

        // The first variable set must exist before the bridge can populate it.
        _bridge.update_bindings( _shader->get_or_create_variable_set( 0 ) );
    }

    void_t on_init( void_t ) noexcept override
    {
        motor::io::database_t db( DATAPATH, "working", "data" );
        auto const source =
            shader_source::read( db, motor::io::location_t( "shaders.15_wire_shader_slots.msl" ) );

        if( source.empty() || !make_cube() )
        {
            close();
            return;
        }

        _checker = shader_quad::make_checkerboard();
        _shader = motor::shared( gfx::msl_object_t( "render_shader" ) );
        _shader->add( gfx::msl_api_type::msl_4_0, source );
        _shader->link_geometry( _cube.name() );

        gfx::render_state_sets_t state;
        state.depth_s.do_change = true;
        state.depth_s.ss.do_activate = true;
        state.depth_s.ss.do_depth_write = true;

        state.polygon_s.do_change = true;
        state.polygon_s.ss.do_activate = true;
        state.polygon_s.ss.ff = gfx::front_face::counter_clock_wise;
        state.polygon_s.ss.cm = gfx::cull_mode::back;
        state.polygon_s.ss.fm = gfx::fill_mode::fill;

        state.clear_s.do_change = true;
        state.clear_s.ss.do_activate = true;
        state.clear_s.ss.do_color_clear = true;
        state.clear_s.ss.do_depth_clear = true;
        state.clear_s.ss.clear_color = vec4_t( 0.08f, 0.08f, 0.10f, 1.0f );
        _state.add_render_state_set( state );

        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "Wire inputs for shader variables";

        _camera.make_perspective_fov( float_t( window.w ), float_t( window.h ),
            motor::math::angle< float_t >::degree_to_radian( 45.0f ), 0.1f, 100.0f );
        _camera.look_at( vec3_t( 0.0f, 0.0f, -3.0f ), vec3_t::up, vec3_t( 0.0f ) );

        bind_inputs();
        create_window( window );
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t events ) noexcept override
    {
        auto const & size = events.resize_msg;

        if( events.resize_changed && size.resize && size.w && size.h )
        {
            _camera.set_sensor_dims( float_t( size.w ), float_t( size.h ) );
            _camera.perspective_fov();

            auto * const projection =
                _bridge.borrow_inputs().borrow_by_cast< matrix_input_t >( "proj" );
            projection->set_value( _camera.get_proj_matrix() );
        }

        if( events.close_changed )
        {
            close();
        }
    }

    void_t on_graphics( graphics_data_in_t data ) noexcept override
    {
        if( !_world )
        {
            return;
        }

        _angle = std::fmod( _angle + data.sec_dt, motor::math::constants< float_t >::pix2() );

        motor::math::m3d::trafof_t transform;
        transform.rotate_by_axis_fr( vec3_t( 1.0f, 1.0f, 0.0f ).normalized(), _angle );

        _world->set_and_exchange( transform.get_transformation() );
        _bridge.pull_data();
    }

    void_t on_first_frame(
        window_id_t const, gfx::gen4::frontend_ptr_t const fe, render_data_in_t ) noexcept override
    {
        fe->configure< gfx::state_object_t >( &_state );
        fe->configure< gfx::geometry_object_t >( &_cube );
        fe->configure< gfx::image_object_t >( &_checker );
        fe->configure< gfx::msl_object_t >( _shader );
    }

    void_t on_render(
        window_id_t const, gfx::gen4::frontend_ptr_t const fe, render_data_in_t ) noexcept override
    {
        fe->push( &_state );
        fe->render( _shader, gfx::gen4::backend_t::render_detail_t{} );
        fe->pop( gfx::gen4::backend_t::pop_type::render_state );
    }

    bool_t on_tool( window_id_t const, tool_data_ref_t ) noexcept override
    {
        if( ImGui::Begin( "Shader inputs" ) )
        {
            motor::tool::imgui_property::handle( "Texture and tint", _properties );
        }
        ImGui::End();

        return true;
    }

    void_t on_shutdown( void_t ) noexcept override
    {
        motor::wire::release( motor::move( _world ) );
        _properties.clear();
        _bridge.clear();
        motor::release( motor::move( _shader ) );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< shader_slots_app >();
}
