// SPDX-FileCopyrightText: 2026 Alex Link
// SPDX-License-Identifier: MIT

#include <motor/platform/global.h>
#include <motor/gfx/camera/generic_camera.h>
#include <motor/math/utility/constants.hpp>
#include <motor/graphics/frontend/gen4/frontend.hpp>
#include <motor/graphics/object/geometry_object.h>
#include <motor/graphics/object/msl_object.h>
#include <motor/graphics/object/state_object.h>
#include <motor/graphics/object/streamout_object.h>
#include <motor/tool/imgui/imgui.h>
#include <motor/concurrent/global.h>
#include <motor/io/global.h>
#include <motor/log/global.h>
#include <motor/memory/global.h>
#include <motor/profiling/global.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string_view>

using namespace motor::core::types;

namespace
{
namespace gfx = motor::graphics;
using vec3_t = motor::math::vec3f_t;
using vec4_t = motor::math::vec4f_t;
using mat4_t = motor::math::mat4f_t;
using frontend_t = gfx::gen4::frontend_ptr_t;

// As in 01: id = x * side^2 + y * side + z. The density pass has
// one extra sample on each side so every visible point has six neighbors.
motor::sstring_t const lattice = R"(
            int_t idx = vid ;
            int_t xy = idx / u_side ;
            int_t x = xy / u_side ;
            int_t y = xy - x * u_side ;
            int_t z = idx - xy * u_side ;
            vec3_t ijk = vec3_t( float_t( x ), float_t( y ), float_t( z ) ) ;
)";

motor::sstring_t const density_shader = R"(
config sample_field
{
    vertex_shader
    {
        uint_t vid : vertex_id ;
        int_t u_side ;
        int_t u_shape ;
        vec3_t u_center ;
        float_t u_radius ;
        float_t u_ring_radius ;
        float_t u_frequency ;
        out vec4_t pos : position ;

        void main()
        {
)" + lattice + R"(
            float_t step_size = 2.0 / float_t( u_side - 3 ) ;
            vec3_t p = ( ijk - vec3_t( 1.0, 1.0, 1.0 ) ) * step_size - vec3_t( 1.0, 1.0, 1.0 ) ;
            vec3_t q = p - u_center ;
            float_t d = length( q ) - u_radius ;
            if( u_shape == 1 )
            {
                vec2_t ring = vec2_t( length( q.xz ) - u_ring_radius, q.y ) ;
                d = length( ring ) - u_radius ;
            }
            if( u_shape == 2 )
            {
                vec3_t phase = q * u_frequency ;
                vec3_t cs = cos( phase ) ;
                d = dot( sin( phase ), cs.yzx ) ;
            }
            out.pos = vec4_t( d, 0.0, 0.0, 0.0 ) ;
        }
    }
}
)";

// This pass knows nothing about the shape. Its output is a dense (N+1)^3
// field: xyz = unit gradient (zero for a flat stencil), w = scalar field value.
motor::sstring_t const normal_shader = R"(
config field_normals
{
    vertex_shader
    {
        uint_t vid : vertex_id ;
        int_t u_side ;
        int_t u_method ;
        data_buffer_t u_samples ;
        out vec4_t pos : position ;

        void main()
        {
)" + lattice + R"(
            int_t sy = u_side + 2 ;
            int_t sx = sy * sy ;
            int_t c = ( x + 1 ) * sx + ( y + 1 ) * sy + z + 1 ;

            vec4_t center = fetch_data( u_samples, c ) ;
            vec4_t xp = fetch_data( u_samples, c + sx ) ;
            vec4_t xm = fetch_data( u_samples, c - sx ) ;
            vec4_t yp = fetch_data( u_samples, c + sy ) ;
            vec4_t ym = fetch_data( u_samples, c - sy ) ;
            vec4_t zp = fetch_data( u_samples, c + 1 ) ;
            vec4_t zm = fetch_data( u_samples, c - 1 ) ;

            vec3_t hi = vec3_t( xp.x, yp.x, zp.x ) ;
            vec3_t lo = vec3_t( xm.x, ym.x, zm.x ) ;
            vec3_t gradient = hi - lo ;
            if( u_method == 1 )
            {
                vec3_t a = hi - vec3_t( center.x, center.x, center.x ) ;
                vec3_t b = vec3_t( center.x, center.x, center.x ) - lo ;
                gradient = a / max( length( a ), 0.000001 ) + b / max( length( b ), 0.000001 ) ;
            }
            vec3_t n = vec3_t( 0.0, 0.0, 0.0 ) ;
            if( length( gradient ) > 0.00001 ) { n = normalize( gradient ) ; }
            out.pos = vec4_t( n, center.x ) ;
        }
    }
}
)";

// Cube and line passes address the same unpadded lattice. Keep the iso level
// here: changing it shifts the surface, not the gradient of the field.
motor::sstring_t const visible_sample = R"(
        uint_t vid : vertex_id ;
        int_t u_side ;
        data_buffer_t u_normals ;
        vec4_t u_section ;
        vec4_t u_view ;
        float_t u_band ;
        out vec4_t pos : position ;
        out vec4_t color : color ;

        void main()
        {
)" + lattice + R"(
            float_t h = 2.0 / float_t( u_side - 1 ) ;
            vec3_t p = ijk * h - vec3_t( 1.0, 1.0, 1.0 ) ;
            vec4_t field = fetch_data( u_normals, idx ) ;
            vec3_t n = field.xyz ;
            float_t d = field.w - u_view.x ;
            float_t layer = dot( ijk, u_section.xyz ) - u_section.w ;
            float_t visible = 1.0 ;
            if( u_view.y == 0.0 && abs( d ) > u_band ) { visible = 0.0 ; }
            if( u_view.y == 1.0 && ( d >= 0.0 || layer > 0.0 ) ) { visible = 0.0 ; }
            if( u_view.y == 2.0 && abs( layer ) > 0.5 ) { visible = 0.0 ; }
            out.pos = vec4_t( p, 1.0 ) ;
)";

motor::sstring_t const display_shader = R"(
config display_normals
{
    vertex_shader
    {
        int_t u_shape ;
        vec3_t u_center ;
        float_t u_ring_radius ;
        float_t u_frequency ;
)" + visible_sample + R"(
            vec3_t rgb = n * 0.5 + vec3_t( 0.5, 0.5, 0.5 ) ;
            if( u_view.z == 1.0 )
            {
                vec3_t light = normalize( vec3_t( -0.5, 0.8, 0.6 ) ) ;
                float_t diffuse = max( dot( n, light ), 0.0 ) ;
                rgb = vec3_t( 0.13, 0.69, 0.67 ) * ( 0.18 + 0.82 * diffuse ) ;
            }
            if( u_view.z == 2.0 )
            {
                vec3_t q = p - u_center ;
                vec3_t reference = q ;
                if( u_shape == 1 )
                {
                    float_t r = length( q.xz ) ;
                    reference = vec3_t( 0.0, 0.0, 0.0 ) ;
                    if( r > 0.00001 )
                    {
                        vec3_t radial = vec3_t( q.x, 0.0, q.z ) / r ;
                        reference = q - radial * u_ring_radius ;
                    }
                }
                if( u_shape == 2 )
                {
                    vec3_t phase = q * u_frequency ;
                    vec3_t sn = sin( phase ) ;
                    vec3_t cs = cos( phase ) ;
                    reference = ( cs ' cs.yzx ) - ( sn ' sn.zxy ) ;
                }
                rgb = vec3_t( 0.45, 0.45, 0.45 ) ;
                if( length( reference ) > 0.00001 && length( n ) > 0.0 )
                {
                    float_t chord = length( n - normalize( reference ) ) ;
                    float_t angle = 2.0 * asin( min( 0.5 * chord, 1.0 ) ) ;
                    float_t error = clamp( angle * 57.29578 / u_view.w, 0.0, 1.0 ) ;
                    rgb = mix( vec3_t( 0.09, 0.34, 0.59 ), vec3_t( 1.0, 0.82, 0.24 ), min( error * 2.0, 1.0 ) ) ;
                    rgb = mix( rgb, vec3_t( 0.96, 0.13, 0.16 ), max( error * 2.0 - 1.0, 0.0 ) ) ;
                }
            }
            out.color = vec4_t( rgb, visible ) ;
        }
    }
    geometry_shader
    {
        in points ;
        out triangles[ max_verts = 24 ] ;
        inout vec4_t pos : position ;
        inout vec4_t color : color ;
        mat4_t u_vp ;
        float_t u_extent ;

        void main()
        {
            int i = 0 ;
            if( in[i].color.w > 0.5 )
            {
                for( int face = 0 ; face < 6 ; face++ )
                {
                    vec3_t normal = vec3_t( 0.0, 0.0, 1.0 ) ;
                    vec3_t u = vec3_t( 1.0, 0.0, 0.0 ) ;
                    vec3_t v = vec3_t( 0.0, 1.0, 0.0 ) ;
                    if( face == 1 ) { normal = vec3_t( 0.0, 0.0, -1.0 ) ; u = vec3_t( -1.0, 0.0, 0.0 ) ; }
                    if( face == 2 ) { normal = vec3_t( 1.0, 0.0, 0.0 ) ; u = vec3_t( 0.0, 0.0, -1.0 ) ; }
                    if( face == 3 ) { normal = vec3_t( -1.0, 0.0, 0.0 ) ; u = vec3_t( 0.0, 0.0, 1.0 ) ; }
                    if( face == 4 ) { normal = vec3_t( 0.0, 1.0, 0.0 ) ; v = vec3_t( 0.0, 0.0, -1.0 ) ; }
                    if( face == 5 ) { normal = vec3_t( 0.0, -1.0, 0.0 ) ; v = vec3_t( 0.0, 0.0, 1.0 ) ; }

                    vec4_t col = vec4_t( in[i].color.xyz, 1.0 ) ;
                    vec3_t c = in[i].pos.xyz + normal * u_extent ;
                    out.pos = u_vp * vec4_t( c - ( u + v ) * u_extent, 1.0 ) ;
                    out.color = col ; emit_vertex() ;
                    out.pos = u_vp * vec4_t( c + ( u - v ) * u_extent, 1.0 ) ;
                    out.color = col ; emit_vertex() ;
                    out.pos = u_vp * vec4_t( c + ( v - u ) * u_extent, 1.0 ) ;
                    out.color = col ; emit_vertex() ;
                    out.pos = u_vp * vec4_t( c + ( u + v ) * u_extent, 1.0 ) ;
                    out.color = col ; emit_vertex() ;
                    end_primitive() ;
                }
            }
        }
    }

    pixel_shader
    {
        inout vec4_t color : color ;
        void main() { out.color = in.color ; }
    }
}
)";

motor::sstring_t const line_shader = R"(
config normal_lines
{
    vertex_shader
    {
)" + visible_sample + R"(
            out.color = vec4_t( n, visible ) ;
        }
    }

    geometry_shader
    {
        in points ;
        out lines[ max_verts = 2 ] ;
        inout vec4_t pos : position ;
        inout vec4_t color : color ;
        mat4_t u_vp ;
        float_t u_length ;

        void main()
        {
            int i = 0 ;
            vec3_t n = in[i].color.xyz ;
            if( in[i].color.w > 0.5 && length( n ) > 0.0 )
            {
                out.pos = u_vp * in[i].pos ;
                out.color = vec4_t( 0.12, 0.08, 0.18, 1.0 ) ;
                emit_vertex() ;
                out.pos = u_vp * vec4_t( in[i].pos.xyz + n * u_length, 1.0 ) ;
                out.color = vec4_t( 1.0, 0.95, 0.72, 1.0 ) ;
                emit_vertex() ;
                end_primitive() ;
            }
        }
    }

    pixel_shader
    {
        inout vec4_t color : color ;
        void main() { out.color = in.color ; }
    }
}
)";

class density_normals : public motor::application::app
{
    static constexpr int_t max_cells = 64;
    static constexpr float_t panel_width = 300.0f;

    enum shape_type : int_t { sphere, torus, gyroid };

    struct settings
    {
        int_t cells = 32;
        int_t shape = sphere;
        float_t center[ 3 ] = {};
        float_t radius = 0.80f;
        float_t ring_radius = 0.61f;
        float_t tube_radius = 0.24f;
        float_t periods = 1.5f;
        float_t iso[ 3 ] = {};
        int_t method = 0;
        int_t view = 0; // surface, cutaway, slice
        int_t axis = 2;
        int_t layer = 16;
        int_t color = 0;
        float_t error_range = 1.0f;
        bool_t vectors = true;
        float_t length = 1.7f;
        float_t size = 0.74f;
        float_t yaw = -0.62f;
        float_t pitch = 0.36f;
        float_t zoom = 1.0f;
    } _ui;

    gfx::geometry_object_t _points;
    gfx::streamout_object_t _samples;
    gfx::streamout_object_t _normals;
    gfx::state_object_t _state;
    gfx::msl_object_mtr_t _density = nullptr;
    gfx::msl_object_mtr_t _gradient = nullptr;
    gfx::msl_object_mtr_t _display = nullptr;
    gfx::msl_object_mtr_t _lines = nullptr;
    motor::gfx::generic_camera_t _camera;
    float_t _width = 1280.0f;
    float_t _height = 800.0f;
    bool_t _d3d;
    bool_t _smoke;
    bool_t * _passed;
    size_t _draws = 0;
    std::chrono::steady_clock::time_point _start;

    static size_t sample_count( int_t const cells ) noexcept
    {
        size_t const side = size_t( cells ) + 1;
        return side * side * side;
    }

    mat4_t view_projection() noexcept
    {
        vec3_t eye( std::sin( _ui.yaw ) * std::cos( _ui.pitch ), std::sin( _ui.pitch ),
            std::cos( _ui.yaw ) * std::cos( _ui.pitch ) );
        vec3_t up( 0.0f, 1.0f, 0.0f );
        if( _ui.view == 2 )
        {
            eye = vec3_t( 0.0f );
            eye[ _ui.axis ] = 1.0f;
            if( _ui.axis == 1 ) up = vec3_t( 0.0f, 0.0f, -1.0f );
        }
        float_t const panel = _width > panel_width * 2.0f ? panel_width + 24.0f : 0.0f;
        float_t const units = 2.4f / ( std::min( _width - panel, _height ) * _ui.zoom );
        _camera.make_orthographic( _width * units, _height * units, 0.1f, 12.0f );
        _camera.look_at( eye * 6.0f, up, vec3_t( 0.0f ) );
        auto proj = _camera.get_proj_matrix();
        proj[ 3 ] = panel / _width;
        return proj * _camera.get_view_matrix();
    }

    static gfx::msl_object_mtr_safe_t make_pass( motor::string_in_t name,
        motor::sstring_in_t source ) noexcept
    {
        gfx::msl_object_t shader( name );
        shader.add( gfx::msl_api_type::msl_4_0, motor::from_std( source ) );
        shader.link_geometry( "lattice" );
        shader.add_empty_variable_set();
        return motor::shared( std::move( shader ) );
    }

    void_t update_variables() noexcept
    {
        vec3_t const center( _ui.center[ 0 ], _ui.center[ 1 ], _ui.center[ 2 ] );
        // The domain spans two units. The gyroid is not a distance field:
        // near its zero surface the gradient magnitude is about 1.5 * frequency.
        float_t const frequency = motor::math::constants< float_t >::pi() * _ui.periods;
        float_t const band = 0.65f * ( 2.0f / float_t( _ui.cells ) ) *
            ( _ui.shape == gyroid ? 1.5f * frequency : 1.0f );
        for( auto * shader : { _density, _display } )
        {
            auto * vars = shader->borrow_variable_set( 0 ).vs;
            vars->data_variable< int_t >( "u_shape" )->set( _ui.shape );
            vars->data_variable< vec3_t >( "u_center" )->set( center );
            vars->data_variable< float_t >( "u_ring_radius" )->set( _ui.ring_radius );
            vars->data_variable< float_t >( "u_frequency" )->set( frequency );
        }
        auto * field = _density->borrow_variable_set( 0 ).vs;
        field->data_variable< int_t >( "u_side" )->set( _ui.cells + 3 );
        field->data_variable< float_t >( "u_radius" )->set(
            _ui.shape == torus ? _ui.tube_radius : _ui.radius );

        auto * gradient = _gradient->borrow_variable_set( 0 ).vs;
        gradient->data_variable< int_t >( "u_side" )->set( _ui.cells + 1 );
        gradient->data_variable< int_t >( "u_method" )->set( _ui.method );

        auto const vp = view_projection();
        vec4_t section( 0.0f, 0.0f, 0.0f, float_t( _ui.layer ) );
        section[ _ui.axis ] = 1.0f;
        for( auto * shader : { _display, _lines } )
        {
            auto * vars = shader->borrow_variable_set( 0 ).vs;
            vars->data_variable< int_t >( "u_side" )->set( _ui.cells + 1 );
            vars->data_variable< vec4_t >( "u_section" )->set( section );
            vars->data_variable< float_t >( "u_band" )->set( band );
            vars->data_variable< vec4_t >( "u_view" )->set(
                vec4_t( _ui.iso[ _ui.shape ], float_t( _ui.view ), float_t( _ui.color ), _ui.error_range ) );
            vars->data_variable< mat4_t >( "u_vp" )->set( vp );
        }
        auto * display = _display->borrow_variable_set( 0 ).vs;
        display->data_variable< float_t >( "u_extent" )->set( _ui.size / float_t( _ui.cells ) );
        _lines->borrow_variable_set( 0 ).vs->data_variable< float_t >( "u_length" )
            ->set( _ui.length * 2.0f / float_t( _ui.cells ) );
    }

  public:

    density_normals( bool_t d3d, bool_t smoke, bool_t * passed ) noexcept
        : _d3d( d3d ), _smoke( smoke ), _passed( passed )
    {
    }

    void_t on_init() noexcept override
    {
        _start = std::chrono::steady_clock::now();
        motor::application::window_info_t wi;
        wi.window_name = _d3d ? "motor | Density normals | D3D11" : "motor | Density normals | GL4";
        wi.x = 60;
        wi.y = 60;
        wi.w = int_t( _width );
        wi.h = int_t( _height );
        wi.gen = _d3d ? motor::application::graphics_generation::gen4_d3d11
                      : motor::application::graphics_generation::gen4_gl4;
        send_window_message( create_window( wi ), []( window_view & wnd )
        {
            wnd.send_message( motor::application::show_message( { true } ) );
            wnd.send_message( motor::application::vsync_message_t( { true } ) );
        } );

        // Geometry only supplies the draw range. Reuse the largest domain for all passes.
        gfx::vertex_buffer_t vb;
        vb.add_layout_element(
            gfx::vertex_attribute::position, gfx::type::tfloat, gfx::type_struct::vec1 );
        vb.resize( sample_count( max_cells + 2 ) ).update< float_t >( []( float_t * data, size_t n ) {
            std::fill_n( data, n, 0.0f );
        } );
        _points = gfx::geometry_object_t( "lattice", gfx::primitive_type::points, std::move( vb ) );

        auto const make_buffer = []( motor::string_in_t name, size_t count )
        {
            gfx::vertex_buffer_t layout;
            layout.add_layout_element(
                gfx::vertex_attribute::position, gfx::type::tfloat, gfx::type_struct::vec4 );
            gfx::streamout_object_t buffer( name, std::move( layout ) );
            buffer.resize( count );
            return buffer;
        };
        _samples = make_buffer( "samples", sample_count( max_cells + 2 ) );
        _normals = make_buffer( "normals", sample_count( max_cells ) );

        _density = make_pass( "sample_field", density_shader );
        _gradient = make_pass( "field_normals", normal_shader );
        _display = make_pass( "display_normals", display_shader );
        _lines = make_pass( "normal_lines", line_shader );
        _gradient->borrow_variable_set( 0 ).vs->array_variable_streamout( "u_samples" )
            ->set( "samples" );
        for( auto * shader : { _display, _lines } )
            shader->borrow_variable_set( 0 ).vs->array_variable_streamout( "u_normals" )
                ->set( "normals" );
        update_variables();

        gfx::render_state_sets_t rs;
        rs.depth_s.do_change = true;
        rs.depth_s.ss.do_activate = true;
        rs.depth_s.ss.do_depth_write = true;
        rs.polygon_s.do_change = true;
        rs.polygon_s.ss.do_activate = false;
        rs.clear_s.do_change = true;
        rs.clear_s.ss.do_activate = true;
        rs.clear_s.ss.do_color_clear = true;
        rs.clear_s.ss.do_depth_clear = true;
        rs.clear_s.ss.clear_color = vec4_t( 0.034f, 0.044f, 0.065f, 1.0f );
        _state = gfx::state_object_t( "density_state" );
        _state.add_render_state_set( rs );
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t sv ) noexcept override
    {
        if( sv.close_changed ) close();
        if( sv.resize_changed && sv.resize_msg.w && sv.resize_msg.h )
        {
            _width = float_t( sv.resize_msg.w );
            _height = float_t( sv.resize_msg.h );
        }
    }

    void_t on_graphics( graphics_data_in_t ) noexcept override
    {
        update_variables();
    }

    void_t on_first_frame( window_id_t const, frontend_t fe, render_data_in_t ) noexcept override
    {
        fe->configure< gfx::state_object_t >( &_state );
        fe->configure< gfx::geometry_object_t >( &_points );
        fe->configure< gfx::streamout_object_t >( &_samples );
        fe->configure< gfx::streamout_object_t >( &_normals );
        for( auto * shader : { _density, _gradient, _display, _lines } )
            fe->configure< gfx::msl_object_t >( shader );
    }

    void_t on_render( window_id_t const, frontend_t fe, render_data_in_t ) noexcept override
    {
        for( auto * shader : { _density, _gradient, _display, _lines } )
        {
            auto const status = fe->decode( shader );
            if( _smoke && status.second == gfx::result::failed )
            {
                motor::log::global_t::error( "[density normals] shader failed: " + shader->name() );
                close();
                return;
            }
            if( status.first != gfx::object_state::ready || status.second != gfx::result::ok )
                return;
        }

        gfx::gen4::backend_t::render_detail_t draw;
        fe->push( &_state );

        // Only the density pass writes the halo. Every other pass uses N+1 points per axis.
        draw.num_elems = sample_count( _ui.cells + 2 );
        fe->use( &_samples );
        fe->render( _density, draw );
        fe->unuse( gfx::gen4::backend::unuse_type::streamout );

        draw.num_elems = sample_count( _ui.cells );
        fe->use( &_normals );
        fe->render( _gradient, draw );
        fe->unuse( gfx::gen4::backend::unuse_type::streamout );

        fe->render( _display, draw );
        if( _ui.vectors ) fe->render( _lines, draw );
        fe->pop( gfx::gen4::backend::pop_type::render_state );
        ++_draws;
    }

    bool_t on_tool( window_id_t const, tool_data_ref_t ) noexcept override
    {
        auto const & io = ImGui::GetIO();
        if( !io.WantCaptureMouse && !_smoke )
        {
            if( _ui.view != 2 && ImGui::IsMouseDragging( ImGuiMouseButton_Left ) )
            {
                _ui.yaw -= io.MouseDelta.x * 0.008f;
                _ui.pitch = std::clamp( _ui.pitch + io.MouseDelta.y * 0.008f, -1.53f, 1.53f );
            }
            _ui.zoom = std::clamp( _ui.zoom * std::pow( 1.1f, io.MouseWheel ), 0.5f, 3.0f );
        }

        ImGui::SetNextWindowPos( ImVec2( 12, 12 ), ImGuiCond_FirstUseEver );
        ImGui::SetNextWindowSize( ImVec2( panel_width, 0 ) );
        if( ImGui::Begin( "Density normals", nullptr,
                ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoResize ) )
        {
            ImGui::Text( "%d x %d x %d cells", _ui.cells, _ui.cells, _ui.cells );
            ImGui::TextDisabled( "%zu densities | %zu normals",
                sample_count( _ui.cells + 2 ), sample_count( _ui.cells ) );
            ImGui::BeginDisabled( _smoke );
            ImGui::PushItemWidth( 178.0f );
            ImGui::SeparatorText( "Density field" );
            ImGui::Combo( "Shape", &_ui.shape, "Sphere\0Torus\0Gyroid\0" );
            int_t const previous = _ui.cells;
            if( ImGui::SliderInt(
                    "Cells", &_ui.cells, 4, max_cells, "%d", ImGuiSliderFlags_AlwaysClamp ) )
                _ui.layer =
                    int_t( std::round( float_t( _ui.layer * _ui.cells ) / float_t( previous ) ) );
            ImGui::SliderFloat3( _ui.shape == gyroid ? "Offset" : "Center", _ui.center,
                -1.0f, 1.0f, "%.2f" );
            if( _ui.shape == sphere )
                ImGui::SliderFloat(
                    "Radius", &_ui.radius, 0.05f, 1.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp );
            else if( _ui.shape == torus )
            {
                ImGui::SliderFloat( "Ring radius", &_ui.ring_radius, 0.1f, 1.0f, "%.3f",
                    ImGuiSliderFlags_AlwaysClamp );
                ImGui::SliderFloat( "Tube radius", &_ui.tube_radius, 0.05f, 0.5f, "%.3f",
                    ImGuiSliderFlags_AlwaysClamp );
            }
            else
            {
                float_t const max_periods = std::min( 3.0f, float_t( _ui.cells ) / 6.0f );
                _ui.periods = std::min( _ui.periods, max_periods );
                ImGui::SliderFloat( "Periods", &_ui.periods, 0.5f, max_periods, "%.2f",
                    ImGuiSliderFlags_AlwaysClamp );
            }
            float_t const range = _ui.shape == gyroid ? 1.4f : 0.5f;
            ImGui::SliderFloat( "Iso level", &_ui.iso[ _ui.shape ], -range, range, "%.3f",
                ImGuiSliderFlags_AlwaysClamp );

            ImGui::SeparatorText( "Gradient" );
            ImGui::Combo( "Method", &_ui.method, "Central difference\0Verzerrt 2014\0" );
            ImGui::Combo( "Color", &_ui.color, "Normal RGB\0Lighting\0Angular error\0" );
            if( _ui.color == 2 )
                ImGui::SliderFloat( "Red at", &_ui.error_range, 0.1f, 10.0f, "%.2f deg",
                    ImGuiSliderFlags_AlwaysClamp );
            ImGui::Checkbox( "Normal vectors", &_ui.vectors );
            if( _ui.vectors )
                ImGui::SliderFloat( "Length", &_ui.length, 0.5f, 4.0f, "%.2f cells",
                    ImGuiSliderFlags_AlwaysClamp );

            ImGui::SeparatorText( "Display" );
            ImGui::Combo( "View", &_ui.view, "Surface\0Cutaway\0Slice\0" );
            ImGui::BeginDisabled( _ui.view == 0 );
            ImGui::RadioButton( "X", &_ui.axis, 0 );
            ImGui::SameLine();
            ImGui::RadioButton( "Y", &_ui.axis, 1 );
            ImGui::SameLine();
            ImGui::RadioButton( "Z", &_ui.axis, 2 );
            ImGui::SliderInt(
                "Layer", &_ui.layer, 0, _ui.cells, "%d", ImGuiSliderFlags_AlwaysClamp );
            ImGui::EndDisabled();
            ImGui::SliderFloat(
                "Cube size", &_ui.size, 0.1f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp );
            ImGui::SliderFloat(
                "Zoom", &_ui.zoom, 0.5f, 3.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp );
            ImGui::PopItemWidth();
            ImGui::Separator();
            if( _ui.color == 2 )
            {
                ImGui::TextColored( ImVec4( 0.25f, 0.6f, 1, 1 ), "0 deg" );
                ImGui::SameLine();
                ImGui::TextColored( ImVec4( 1, 0.82f, 0.24f, 1 ), "%.2f", _ui.error_range * 0.5f );
                ImGui::SameLine();
                ImGui::TextColored( ImVec4( 1, 0.28f, 0.25f, 1 ), "%.2f+ deg", _ui.error_range );
            }
            if( _ui.color == 0 )
            {
                ImGui::TextColored( ImVec4( 1, 0.36f, 0.36f, 1 ), "R: X" );
                ImGui::SameLine();
                ImGui::TextColored( ImVec4( 0.36f, 1, 0.52f, 1 ), "G: Y" );
                ImGui::SameLine();
                ImGui::TextColored( ImVec4( 0.4f, 0.63f, 1, 1 ), "B: Z" );
            }
            if( ImGui::Button( "Reset" ) ) _ui = settings{};
            ImGui::EndDisabled();
        }
        ImGui::End();
        return true;
    }

    void_t on_frame_done() noexcept override
    {
        if( !_smoke ) return;
        if( _draws == 60 )
        {
            _ui.shape = torus;
            _ui.view = 0;
            _ui.color = 1;
            _ui.cells = 64;
            _ui.vectors = false;
        }
        if( _draws == 120 )
        {
            _ui.method = 1;
            _ui.view = 1;
            _ui.color = 2;
            _ui.axis = 0;
            _ui.cells = 32;
        }
        if( _draws == 180 )
        {
            _ui.shape = gyroid;
            _ui.view = 2;
            _ui.vectors = true;
            _ui.axis = 1;
            _ui.color = 0;
            _ui.center[ 0 ] = 0.25f;
        }
        if( _draws == 240 )
        {
            _ui.method = 0;
            _ui.view = 0;
            _ui.color = 2;
            _ui.axis = 2;
            _ui.layer = 8;
            _ui.cells = 16;
            _ui.iso[ gyroid ] = -0.15f;
        }
        if( _draws == 300 )
        {
            *_passed = true;
            motor::log::global_t::status( "[density normals] 300 density/normal frames submitted" );
            close();
        }
    }

    void_t on_update( update_data_in_t ) noexcept override
    {
        if( _smoke && std::chrono::steady_clock::now() - _start > std::chrono::seconds( 45 ) )
        {
            motor::log::global_t::error( "[density normals] smoke timeout" );
            close();
        }
    }

    void_t on_last_frame( window_id_t const, frontend_t fe, render_data_in_t ) noexcept override
    {
        for( auto * shader : { _lines, _display, _gradient, _density } )
            fe->release< gfx::msl_object_t >( shader );
        fe->release< gfx::streamout_object_t >( &_normals );
        fe->release< gfx::streamout_object_t >( &_samples );
        fe->release< gfx::geometry_object_t >( &_points );
        fe->release< gfx::state_object_t >( &_state );
    }

    void_t on_shutdown() noexcept override
    {
        motor::release( motor::move( _lines ) );
        motor::release( motor::move( _display ) );
        motor::release( motor::move( _gradient ) );
        motor::release( motor::move( _density ) );
    }
};
} // namespace

int main( int argc, char ** argv )
{
    bool d3d = false, smoke = false, passed = false;
    for( int i = 1; i < argc; ++i )
    {
        std::string_view const arg( argv[ i ] );
        if( arg == "--smoke" ) smoke = true;
#ifdef _WIN32
        else if( arg == "--d3d11" )
            d3d = true;
#endif
        else
            return 2;
    }
    auto carrier = motor::platform::global_t::create_carrier(
        motor::shared( density_normals( d3d, smoke, &passed ) ) );
    int const result = carrier->exec();
    motor::release( motor::move( carrier ) );
    motor::concurrent::global::deinit();
    motor::io::global::deinit();
    motor::profiling::global::deinit();
    motor::log::global::deinit();
    auto const remaining = motor::memory::global::dump_to_std();
    return result != 0 ? result : ( remaining != 0 || ( smoke && !passed ) ? 1 : 0 );
}
