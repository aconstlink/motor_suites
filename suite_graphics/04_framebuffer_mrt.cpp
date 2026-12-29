#include <motor/platform/global.h>

#include <motor/graphics/object/geometry_object.h>
#include <motor/graphics/object/framebuffer_object.h>
#include <motor/graphics/object/image_object.h>
#include <motor/graphics/object/msl_object.h>
#include <motor/graphics/object/state_object.h>

#include <motor/geometry/3d/cube.h>
#include <motor/geometry/mesh/flat_tri_mesh.h>
#include <motor/geometry/mesh/tri_mesh.h>
#include <motor/gfx/camera/generic_camera.h>
#include <motor/math/utility/3d/transformation.hpp>
#include <motor/math/utility/angle.hpp>

#include <cmath>

using namespace motor::core::types;

namespace
{
namespace gfx = motor::graphics;
using backend_t = gfx::gen4::backend_t;
using frontend_t = gfx::gen4::frontend_ptr_t;
using point_t = motor::math::vec3f_t;
using uv_t = motor::math::vec2f_t;
using color_t = motor::math::vec4f_t;

struct vertex
{
    point_t position;
    point_t normal;
    uv_t uv;
};

gfx::geometry_object_t make_cube( void_t )
{
    motor::geometry::tri_mesh_t mesh;
    motor::geometry::cube_t::make( &mesh, {} );

    motor::geometry::flat_tri_mesh_t flat;
    mesh.flatten( flat );

    gfx::vertex_buffer_t vertices;
    vertices.add_layout_element(
        gfx::vertex_attribute::position, gfx::type::tfloat, gfx::type_struct::vec3 );
    vertices.add_layout_element(
        gfx::vertex_attribute::normal, gfx::type::tfloat, gfx::type_struct::vec3 );
    vertices.add_layout_element(
        gfx::vertex_attribute::texcoord0, gfx::type::tfloat, gfx::type_struct::vec2 );

    vertices.resize( flat.get_num_vertices() )
        .update< vertex >( [ & ]( vertex * const data, size_t const count )
    {
        for( size_t i = 0; i < count; ++i )
        {
            data[ i ] = { flat.get_vertex_position_3d( i ), flat.get_vertex_normal_3d( i ),
                flat.get_vertex_texcoord( 0, i ) };
        }
    } );

    gfx::index_buffer_t indices;
    indices.set_layout_element( gfx::type::tuint );
    indices.resize( flat.indices.size() )
        .update< uint_t >( [ & ]( uint_t * const data, size_t const count )
    {
        for( size_t i = 0; i < count; ++i )
        {
            data[ i ] = flat.indices[ i ];
        }
    } );

    return gfx::geometry_object_t(
        "cube", gfx::primitive_type::triangles, std::move( vertices ), std::move( indices ) );
}

gfx::geometry_object_t make_screen_quad( void_t )
{
    gfx::vertex_buffer_t vertices;
    vertices.add_layout_element(
        gfx::vertex_attribute::position, gfx::type::tfloat, gfx::type_struct::vec2 );

    vertices.resize( 6 ).update< uv_t >( []( uv_t * const data, size_t const )
    {
        data[ 0 ] = uv_t( -1.0f, -1.0f );
        data[ 1 ] = uv_t( -1.0f, 1.0f );
        data[ 2 ] = uv_t( 1.0f, 1.0f );

        data[ 3 ] = data[ 0 ];
        data[ 4 ] = data[ 2 ];
        data[ 5 ] = uv_t( 1.0f, -1.0f );
    } );

    return gfx::geometry_object_t(
        "screen_quad", gfx::primitive_type::triangles, std::move( vertices ) );
}

gfx::image_object_t make_checkerboard( void_t )
{
    gfx::image_t image( gfx::image_t::dims_t( 8, 8 ) );

    image.update( []( gfx::image_ptr_t const, gfx::image_t::dims_in_t dims, void_ptr_t const data )
    {
        using pixel_t = motor::math::vector4< uint8_t >;
        auto * const pixels = static_cast< pixel_t * >( data );

        for( size_t y = 0; y < dims.y(); ++y )
        {
            for( size_t x = 0; x < dims.x(); ++x )
            {
                bool_t const light = ( x + y ) % 2 == 0;
                pixels[ y * dims.x() + x ] = light ? pixel_t( 255 ) : pixel_t( 60, 75, 90, 255 );
            }
        }
    } );

    return gfx::image_object_t( "checkerboard", std::move( image ) );
}

class mrt_app : public motor::application::app
{
    static constexpr uint_t width = 800;
    static constexpr uint_t height = 600;
    static constexpr size_t cube_count = 3;

    gfx::framebuffer_object_t _target{ "scene" };
    gfx::state_object_t _scene_state{ "scene_state" };
    gfx::state_object_t _screen_state{ "screen_state" };
    gfx::geometry_object_t _cube;
    gfx::geometry_object_t _quad;
    gfx::image_object_t _texture;

    gfx::msl_object_mtr_t _scene = nullptr;
    gfx::msl_object_mtr_t _display = nullptr;
    float_t _angle = 0.0f;

    void_t init_target( void_t )
    {
        _target.set_target( gfx::color_target_type::rgba_uint_8, 3 )
            .set_target( gfx::depth_stencil_target_type::depth32 )
            .resize( width, height );

        gfx::render_state_sets_t scene;
        scene.depth_s.do_change = true;
        scene.depth_s.ss.do_activate = true;
        scene.depth_s.ss.do_depth_write = true;

        scene.clear_s.do_change = true;
        scene.clear_s.ss.do_activate = true;
        scene.clear_s.ss.do_color_clear = true;
        scene.clear_s.ss.do_depth_clear = true;
        scene.clear_s.ss.clear_color = color_t( 0.06f, 0.08f, 0.12f, 1.0f );

        scene.view_s.do_change = true;
        scene.view_s.ss.do_activate = true;
        scene.view_s.ss.vp = motor::math::vec4ui_t( 0, 0, width, height );

        _scene_state.add_render_state_set( scene );

        gfx::render_state_sets_t screen;
        screen.depth_s.do_change = true;
        screen.depth_s.ss.do_activate = false;

        _screen_state.add_render_state_set( screen );
    }

    void_t init_scene( void_t )
    {
        _scene = motor::shared( gfx::msl_object_t( "render_cubes" ) );
        _scene->add( gfx::msl_api_type::msl_4_0, R"(
            config render_cubes
            {
                vertex_shader
                {
                    mat4_t proj : projection ;
                    mat4_t view : view ;
                    mat4_t world : world ;

                    in vec3_t pos : position ;
                    in vec3_t nrm : normal ;
                    in vec2_t tx : texcoord0 ;

                    out vec4_t pos : position ;
                    out vec3_t nrm : normal ;
                    out vec2_t tx : texcoord0 ;

                    void main()
                    {
                        out.pos = proj * view * world * vec4_t( in.pos, 1.0 ) ;
                        out.nrm = ( world * vec4_t( in.nrm, 0.0 ) ).xyz ;
                        out.tx = in.tx ;
                    }
                }

                pixel_shader
                {
                    tex2d_t tex ;
                    vec4_t tint ;

                    in vec2_t tx : texcoord0 ;
                    in vec3_t nrm : normal ;

                    out vec4_t color0 : color0 ;
                    out vec4_t color1 : color1 ;
                    out vec4_t color2 : color2 ;

                    void main()
                    {
                        vec3_t normal = normalize( in.nrm ) ;
                        vec3_t light = normalize( vec3_t( 1.0, 1.0, -0.5 ) ) ;
                        float_t diffuse = max( 0.0, dot( normal, light ) ) ;

                        out.color0 = texture( tex, in.tx ) ' tint ;
                        out.color1 = vec4_t( normal * 0.5 + as_vec3( 0.5 ), 1.0 ) ;
                        out.color2 = vec4_t( as_vec3( diffuse ), 1.0 ) ;
                    }
                }
            }
        )" );

        _scene->link_geometry( _cube.name() );

        motor::gfx::generic_camera_t camera;
        camera.make_perspective_fov( float_t( width ), float_t( height ),
            motor::math::angle< float_t >::degree_to_radian( 55.0f ), 3.0f, 12.0f );
        camera.look_at( point_t( 0.0f, 0.0f, -6.4f ), point_t::up, point_t( 0.0f ) );

        color_t const colors[ cube_count ] = { color_t( 1.0f, 0.4f, 0.2f, 1.0f ),
            color_t( 0.2f, 0.85f, 0.7f, 1.0f ), color_t( 0.4f, 0.6f, 1.0f, 1.0f ) };

        for( auto const & color : colors )
        {
            auto variables = motor::shared( gfx::variable_set_t() );
            variables->texture_variable( "tex" )->set( _texture.name() );
            variables->data_variable< color_t >( "tint" )->set( color );
            variables->data_variable< motor::math::mat4f_t >( "view" )->set( camera.mat_view() );
            variables->data_variable< motor::math::mat4f_t >( "proj" )->set( camera.mat_proj() );

            _scene->add_variable_set( motor::move( variables ) );
        }
    }

    void_t init_display( void_t )
    {
        _display = motor::shared( gfx::msl_object_t( "inspect_targets" ) );
        _display->add( gfx::msl_api_type::msl_4_0, R"(
            config inspect_targets
            {
                vertex_shader
                {
                    in vec2_t pos : position ;

                    out vec4_t pos : position ;
                    out vec2_t tx : texcoord0 ;

                    void main()
                    {
                        out.pos = vec4_t( in.pos, 0.0, 1.0 ) ;
                        out.tx = in.pos * 0.5 + as_vec2( 0.5 ) ;
                    }
                }

                pixel_shader
                {
                    in vec2_t tx : texcoord0 ;
                    out vec4_t color : color0 ;

                    tex2d_t albedo_map ;
                    tex2d_t normal_map ;
                    tex2d_t light_map ;
                    tex2d_t depth_map ;

                    void main()
                    {
                        vec2_t uv = fract( in.tx * 2.0 ) ;

                        if( in.tx.y >= 0.5 )
                        {
                            if( in.tx.x < 0.5 )
                            {
                                out.color = rt_texture( albedo_map, uv ) ;
                            }
                            else
                            {
                                out.color = rt_texture( normal_map, uv ) ;
                            }
                        }
                        else if( in.tx.x < 0.5 )
                        {
                            float_t d = 1.0 - rt_texture( depth_map, uv ).r ;
                            out.color = vec4_t( as_vec3( d ), 1.0 ) ;
                        }
                        else
                        {
                            out.color = rt_texture( light_map, uv ) ;
                        }
                    }
                }
            }
        )" );

        _display->link_geometry( _quad.name() );

        auto variables = motor::shared( gfx::variable_set_t() );
        variables->texture_variable( "albedo_map" )->set( _target.name() + ".0" );
        variables->texture_variable( "normal_map" )->set( _target.name() + ".1" );
        variables->texture_variable( "light_map" )->set( _target.name() + ".2" );
        variables->texture_variable( "depth_map" )->set( _target.name() + ".depth" );

        _display->add_variable_set( motor::move( variables ) );
    }

    void_t on_init( void_t ) noexcept override
    {
        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "Multiple render targets - color / normals / depth / light";
        create_window( window );

        _cube = make_cube();
        _quad = make_screen_quad();
        _texture = make_checkerboard();

        init_target();
        init_scene();
        init_display();
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t events ) noexcept override
    {
        if( events.close_changed )
        {
            close();
        }
    }

    void_t on_graphics( graphics_data_in_t data ) noexcept override
    {
        _angle = std::fmod( _angle + data.sec_dt, motor::math::constants< float_t >::pix2() );

        // Stagger the cubes in depth so the bottom-left view shows distinct values.
        for( size_t i = 0; i < cube_count; ++i )
        {
            float_t const offset = float_t( i ) - 1.0f;
            motor::math::m3d::trafof_t transform;
            transform.scale_fl( 1.4f );
            transform.rotate_by_axis_fl( point_t( 0.0f, 1.0f, 0.0f ), _angle + offset );
            transform.rotate_by_axis_fl( point_t( 1.0f, 0.0f, 0.0f ), 0.45f );
            transform.translate_fl( point_t( 2.0f * offset, 0.0f, 1.2f * offset ) );

            auto * const vars = _scene->borrow_variable_set( i ).vs;
            vars->data_variable< motor::math::mat4f_t >( "world" )->set(
                transform.get_transformation() );
        }
    }

    void_t on_first_frame(
        window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        fe->configure< gfx::state_object_t >( &_scene_state );
        fe->configure< gfx::state_object_t >( &_screen_state );
        fe->configure< gfx::geometry_object_t >( &_cube );
        fe->configure< gfx::geometry_object_t >( &_quad );
        fe->configure< gfx::image_object_t >( &_texture );
        fe->configure< gfx::framebuffer_object_t >( &_target );
        fe->configure< gfx::msl_object_t >( _scene );
        fe->configure< gfx::msl_object_t >( _display );
    }

    void_t on_render( window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        fe->use( &_target );
        fe->push( &_scene_state );

        for( size_t i = 0; i < cube_count; ++i )
        {
            backend_t::render_detail_t detail;
            detail.varset = i;
            fe->render( _scene, detail );
        }

        fe->pop( backend_t::pop_type::render_state );
        fe->unuse( backend_t::unuse_type::framebuffer );

        fe->push( &_screen_state );
        fe->render( _display, {} );
        fe->pop( backend_t::pop_type::render_state );
    }

    void_t on_shutdown( void_t ) noexcept override
    {
        motor::release( motor::move( _scene ) );
        motor::release( motor::move( _display ) );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< mrt_app >();
}
