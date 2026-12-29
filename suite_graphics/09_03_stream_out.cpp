#include <motor/platform/global.h>

#include <motor/graphics/object/geometry_object.h>
#include <motor/graphics/object/msl_object.h>
#include <motor/graphics/object/streamout_object.h>

#include <utility>

using namespace motor::core::types;

namespace
{
namespace gfx = motor::graphics;
using frontend_t = gfx::gen4::frontend_ptr_t;
using render_detail_t = gfx::gen4::backend_t::render_detail_t;
using vec4_t = motor::math::vec4f_t;

class particles_app : public motor::application::app
{
    static constexpr size_t point_count = 1000;

    gfx::geometry_object_t _quads;
    gfx::geometry_object_t _geometry;
    gfx::streamout_object_t _stream;
    bool_t _has_feedback = false;

    gfx::msl_object_mtr_t _update = nullptr;
    gfx::msl_object_mtr_t _display = nullptr;

    static gfx::vertex_buffer_t make_layout( void_t )
    {
        gfx::vertex_buffer_t vertices;
        vertices.add_layout_element(
            gfx::vertex_attribute::position, gfx::type::tfloat, gfx::type_struct::vec4 );
        vertices.add_layout_element(
            gfx::vertex_attribute::color0, gfx::type::tfloat, gfx::type_struct::vec4 );

        return vertices;
    }

    void_t init_geometry( void_t )
    {
        struct particle
        {
            vec4_t position;
            vec4_t velocity;
        };

        auto vertices = make_layout();
        vertices.resize( point_count )
            .update< particle >( []( particle * const data, size_t const size )
        {
            for( size_t i = 0; i < size; ++i )
            {
                float_t const x = float_t( i % 30 ) * 20.0f - 300.0f;
                float_t const y = 200.0f + float_t( i / 30 ) * 15.0f;
                float_t const mass = float_t( i % 10 + 1 ) * 0.1f;

                // Preserve mass and spawn height in the fourth components.
                data[ i ].position = vec4_t( x, y, 0.0f, mass );
                data[ i ].velocity = vec4_t( 0.0f, 0.0f, 0.0f, y );
            }
        } );

        _geometry = gfx::geometry_object_t(
            "particles", gfx::primitive_type::points, std::move( vertices ) );

        _stream = gfx::streamout_object_t( "feedback", make_layout() );
        _stream.resize( point_count );
    }

    void_t init_quads( void_t )
    {
        // Four consecutive vertices share one stream record via vertex_id / 4.
        gfx::vertex_buffer_t vertices;
        vertices.add_layout_element(
            gfx::vertex_attribute::position, gfx::type::tfloat, gfx::type_struct::vec4 );
        vertices.resize( 4 * point_count )
            .update< vec4_t >( []( vec4_t * const data, size_t const size )
        {
            constexpr float_t radius = 0.005f;

            for( size_t i = 0; i < size; i += 4 )
            {
                data[ i ] = vec4_t( -radius, -radius, 0.0f, 1.0f );
                data[ i + 1 ] = vec4_t( -radius, radius, 0.0f, 1.0f );
                data[ i + 2 ] = vec4_t( radius, radius, 0.0f, 1.0f );
                data[ i + 3 ] = vec4_t( radius, -radius, 0.0f, 1.0f );
            }
        } );

        gfx::index_buffer_t indices;
        indices.set_layout_element( gfx::type::tuint )
            .resize( 6 * point_count )
            .update< uint_t >( []( uint_t * const data, size_t const size )
        {
            for( size_t i = 0; i < size; i += 6 )
            {
                uint_t const first = uint_t( i / 6 ) * 4;

                data[ i ] = first;
                data[ i + 1 ] = first + 1;
                data[ i + 2 ] = first + 2;

                data[ i + 3 ] = first;
                data[ i + 4 ] = first + 2;
                data[ i + 5 ] = first + 3;
            }
        } );

        _quads = gfx::geometry_object_t(
            "quads", gfx::primitive_type::triangles, std::move( vertices ), std::move( indices ) );
    }

    void_t init_update( void_t )
    {
        _update = motor::shared( gfx::msl_object_t( "update_particles" ) );
        _update->add( gfx::msl_api_type::msl_4_0, R"(
            config update_particles
            {
                vertex_shader
                {
                    inout vec4_t pos : position;
                    inout vec4_t vel : color0;

                    float_t u_dt;

                    void main()
                    {
                        float_t mass = in.pos.w;
                        vec3_t acceleration = vec3_t( 0.0, -9.81, 0.0 ) / mass;
                        vec3_t velocity = in.vel.xyz + acceleration * u_dt;
                        vec3_t position_value = in.pos.xyz + velocity * u_dt;

                        if( position_value.y < -1000.0 )
                        {
                            position_value.y = in.vel.w;
                            velocity = as_vec3( 0.0 );
                        }

                        out.pos = vec4_t( position_value, mass );
                        out.vel = vec4_t( velocity, in.vel.w );
                    }
                }
            }
        )" );

        _update->link_geometry( _geometry.name(), _stream.name() );
        _update->add_empty_variable_set();
    }

    void_t init_display( void_t )
    {
        _display = motor::shared( gfx::msl_object_t( "draw_particles" ) );
        _display->add( gfx::msl_api_type::msl_4_0, R"(
            config draw_particles
            {
                vertex_shader
                {
                    inout vec4_t pos : position;
                    out vec4_t color : color;

                    uint_t vid : vertex_id;
                    data_buffer_t u_data;

                    void main()
                    {
                        int_t idx = vid / 4;
                        vec4_t center = fetch_data( u_data, idx * 2 );

                        out.pos = vec4_t( center.xyz * 0.001 + in.pos.xyz, 1.0 );
                        out.color = vec4_t( center.w, 0.7, 1.0, 1.0 );
                    }
                }

                pixel_shader
                {
                    inout vec4_t color : color;

                    void main()
                    {
                        out.color = in.color;
                    }
                }
            }
        )" );

        _display->link_geometry( _quads.name() );
        _display->add_empty_variable_set();

        auto * const vars = _display->borrow_variable_set( 0 ).vs;
        vars->array_variable_streamout( "u_data" )->set( _stream.name() );
    }

    void_t on_init( void_t ) noexcept override
    {
        auto window = motor::application::window_info_t::create(
            100, 100, 800, 600, motor::application::graphics_generation::gen4_auto );
        window.window_name = "Streamout | Particle integration";
        create_window( window );

        init_geometry();
        init_quads();
        init_update();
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
        auto * const vars = _update->borrow_variable_set( 0 ).vs;
        vars->data_variable< float_t >( "u_dt" )->set( data.sec_dt );
    }

    void_t on_first_frame(
        window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        fe->configure< gfx::geometry_object_t >( &_geometry );
        fe->configure< gfx::geometry_object_t >( &_quads );
        fe->configure< gfx::streamout_object_t >( &_stream );
        fe->configure< gfx::msl_object_t >( _update );
        fe->configure< gfx::msl_object_t >( _display );
    }

    void_t on_render( window_id_t const, frontend_t const fe, render_data_in_t ) noexcept override
    {
        if( fe->decode( _update ).first != gfx::object_state::ready ||
            fe->decode( _display ).first != gfx::object_state::ready )
        {
            return;
        }

        // Seed the stream from the geometry once. Each subsequent update reads the previous result.
        render_detail_t update;
        update.feed_from_streamout = _has_feedback;

        fe->use( &_stream );
        fe->render( _update, update );
        fe->unuse( gfx::gen4::backend_t::unuse_type::streamout );
        _has_feedback = true;

        // The draw uses the indexed quads and reads the stream as a data buffer.
        fe->render( _display, {} );
    }

    void_t on_shutdown( void_t ) noexcept override
    {
        motor::release( motor::move( _display ) );
        motor::release( motor::move( _update ) );
    }
};
} // namespace

int_t main( void_t )
{
    return motor::platform::global_t::create_and_exec< particles_app >();
}
