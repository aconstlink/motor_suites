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

// 01 samples the field, 02 estimates its gradient. Here we only need the
// eight corners of each cell, so N cells need N+1 samples and no halo.
// Register the shared MSL library once with the first configuration.
motor::sstring_t const density_shader = R"(
library voxel
{
    vec3_t lattice( in int_t idx, in int_t side )
    {
        int_t xy = idx / side ;
        int_t x = xy / side ;
        int_t y = xy - x * side ;
        int_t z = idx - xy * side ;
        return vec3_t( float_t( x ), float_t( y ), float_t( z ) ) ;
    }
}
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
            vec3_t ijk = msl.voxel.lattice( int_t( vid ), u_side ) ;
            float_t h = 2.0 / float_t( u_side - 1 ) ;
            vec3_t p = ijk * h - vec3_t( 1.0, 1.0, 1.0 ) ;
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

// Verzerrt 2014: corner 0 is bit 7, corner 7 is bit 0. A set bit means
// outside (including equality). In each plane the stride along X is side^2,
// along Y it is side, and the back plane is one sample farther along Z.
//
//        z             z+1
//      1---2          5---6
//   +Y |   |          |   |
//      0---3          4---7
//        +X
motor::sstring_t const classify_shader = R"(
config find_active_cells
{
    vertex_shader
    {
        uint_t vid : vertex_id ;
        int_t u_cells ;
        float_t u_iso ;
        data_buffer_t u_samples ;
        out vec4_t pos : position ;

        float_t face_mask( vec4_t values, float_t iso )
        {
            float_t bits = 0.0 ;
            if( values.x >= iso ) { bits = bits + 8.0 ; }
            if( values.y >= iso ) { bits = bits + 4.0 ; }
            if( values.z >= iso ) { bits = bits + 2.0 ; }
            if( values.w >= iso ) { bits = bits + 1.0 ; }
            return bits ;
        }

        void main()
        {
            vec3_t ijk = msl.voxel.lattice( int_t( vid ), u_cells ) ;
            int_t sy = u_cells + 1 ;
            int_t sx = sy * sy ;
            int_t c = int_t( ijk.x ) * sx + int_t( ijk.y ) * sy + int_t( ijk.z ) ;

            vec4_t v0 = fetch_data( u_samples, c ) ;
            vec4_t v1 = fetch_data( u_samples, c + sy ) ;
            vec4_t v2 = fetch_data( u_samples, c + sy + sx ) ;
            vec4_t v3 = fetch_data( u_samples, c + sx ) ;
            vec4_t v4 = fetch_data( u_samples, c + 1 ) ;
            vec4_t v5 = fetch_data( u_samples, c + sy + 1 ) ;
            vec4_t v6 = fetch_data( u_samples, c + sy + sx + 1 ) ;
            vec4_t v7 = fetch_data( u_samples, c + sx + 1 ) ;

            vec4_t front = vec4_t( v0.x, v1.x, v2.x, v3.x ) ;
            vec4_t back = vec4_t( v4.x, v5.x, v6.x, v7.x ) ;
            float_t mask = 16.0 * face_mask( front, u_iso ) + face_mask( back, u_iso ) ;
            out.pos = vec4_t( ijk, mask ) ;
        }
    }

    geometry_shader
    {
        in points ;
        out points[ max_verts = 1 ] ;
        inout vec4_t pos : position ;

        void main()
        {
            int i = 0 ;
            float_t mask = in[i].pos.w ;
            if( mask > 0.0 && mask < 255.0 )
            {
                out.pos = in[i].pos ;
                emit_vertex() ;
                end_primitive() ;
            }
        }
    }
}
)";

// One point per surviving cell. The three indices and the 8-bit case
// fit exactly into a float4, without packing the entire marker into a float.
motor::sstring_t const display_shader = R"(
config draw_active_cells
{
    vertex_shader
    {
        inout vec4_t pos : position ;
        out vec4_t color : color ;
        vec4_t u_section ;
        float_t u_view ;
        float_t u_step ;
        float_t u_mask ;

        vec3_t cell_color( float_t mask )
        {
            int_t bits = int_t( mask ) ;
            float_t inside = 8.0 ;
            for( int b = 0 ; b < 8 ; b++ )
            {
                int_t upper = bits / 2 ;
                inside = inside - float_t( bits - upper * 2 ) ;
                bits = upper ;
            }
            vec3_t cold = vec3_t( 0.10, 0.48, 0.98 ) ;
            vec3_t mid = vec3_t( 0.19, 0.91, 0.78 ) ;
            vec3_t warm = vec3_t( 1.0, 0.46, 0.18 ) ;
            vec3_t rgb = mix( cold, mid, min( ( inside - 1.0 ) / 3.0, 1.0 ) ) ;
            return mix( rgb, warm, max( ( inside - 4.0 ) / 3.0, 0.0 ) ) ;
        }

        void main()
        {
            vec3_t ijk = in.pos.xyz ;
            float_t mask = in.pos.w ;
            float_t layer = dot( ijk, u_section.xyz ) - u_section.w ;
            float_t visible = 1.0 ;
            if( u_view == 1.0 && layer > 0.0 ) { visible = 0.0 ; }
            if( u_view == 2.0 && layer != 0.0 ) { visible = 0.0 ; }
            if( u_mask > 0.0 && mask != u_mask ) { visible = 0.0 ; }

            vec3_t p = ( ijk + vec3_t( 0.5, 0.5, 0.5 ) ) * u_step - vec3_t( 1.0, 1.0, 1.0 ) ;
            out.pos = vec4_t( p, 1.0 ) ;
            out.color = vec4_t( cell_color( mask ), visible ) ;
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

                    float_t light = 0.73 + dot( normal, vec3_t( -0.12, 0.26, 0.14 ) ) ;
                    vec4_t col = vec4_t( in[i].color.xyz * light, 1.0 ) ;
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

class active_cells : public motor::application::app
{
    static constexpr int_t max_cells = 64;
    static constexpr float_t panel_width = 326.0f;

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
        int_t view = 0; // surface, cutaway, slice
        int_t axis = 2;
        int_t cell[ 3 ] = { 16, 16, 28 };
        int_t mask = 0; // 0 shows every active case.
        bool_t inspect = true;
        float_t size = 0.88f;
        float_t yaw = -0.62f;
        float_t pitch = 0.36f;
        float_t zoom = 1.0f;
    } _ui;

    gfx::geometry_object_t _points;
    gfx::streamout_object_t _samples;
    gfx::streamout_object_t _active;
    gfx::state_object_t _state;
    gfx::msl_object_mtr_t _density = nullptr;
    gfx::msl_object_mtr_t _classify = nullptr;
    gfx::msl_object_mtr_t _display = nullptr;
    motor::gfx::generic_camera_t _camera;
    mat4_t _vp;
    float_t _width = 1280.0f;
    float_t _height = 800.0f;
    bool_t _d3d;
    bool_t _smoke;
    bool_t * _passed;
    size_t _draws = 0;
    std::chrono::steady_clock::time_point _start;

    static size_t cube( size_t const side ) noexcept
    {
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
        motor::sstring_in_t source, bool_t const draw_active = false ) noexcept
    {
        gfx::msl_object_t shader( name );
        shader.add( gfx::msl_api_type::msl_4_0, motor::from_std( source ) );
        if( draw_active ) shader.link_geometry( "lattice", "active_cells" );
        else shader.link_geometry( "lattice" );
        shader.add_empty_variable_set();
        return motor::shared( std::move( shader ) );
    }

    float_t frequency() const noexcept
    {
        return motor::math::constants< float_t >::pi() * _ui.periods;
    }

    void_t update_variables() noexcept
    {
        auto * field = _density->borrow_variable_set( 0 ).vs;
        field->data_variable< int_t >( "u_shape" )->set( _ui.shape );
        field->data_variable< int_t >( "u_side" )->set( _ui.cells + 1 );
        field->data_variable< vec3_t >( "u_center" )->set(
            vec3_t( _ui.center[ 0 ], _ui.center[ 1 ], _ui.center[ 2 ] ) );
        field->data_variable< float_t >( "u_radius" )->set(
            _ui.shape == torus ? _ui.tube_radius : _ui.radius );
        field->data_variable< float_t >( "u_ring_radius" )->set( _ui.ring_radius );
        field->data_variable< float_t >( "u_frequency" )->set( frequency() );

        auto * cells = _classify->borrow_variable_set( 0 ).vs;
        cells->data_variable< int_t >( "u_cells" )->set( _ui.cells );
        cells->data_variable< float_t >( "u_iso" )->set( _ui.iso[ _ui.shape ] );

        vec4_t section( 0.0f, 0.0f, 0.0f, float_t( _ui.cell[ _ui.axis ] ) );
        section[ _ui.axis ] = 1.0f;
        auto * display = _display->borrow_variable_set( 0 ).vs;
        display->data_variable< vec4_t >( "u_section" )->set( section );
        display->data_variable< float_t >( "u_view" )->set( float_t( _ui.view ) );
        display->data_variable< float_t >( "u_mask" )->set( float_t( _ui.mask ) );
        display->data_variable< float_t >( "u_step" )->set( 2.0f / float_t( _ui.cells ) );
        display->data_variable< float_t >( "u_extent" )->set( _ui.size / float_t( _ui.cells ) );
        _vp = view_projection();
        display->data_variable< mat4_t >( "u_vp" )->set( _vp );
    }

    // Independent CPU reference for just the selected cell. It never feeds
    // the GPU classifier. At the iso threshold CPU and GPU rounding can differ.
    float_t reference_value( vec3_t const & p ) const noexcept
    {
        float_t const x = p[ 0 ] - _ui.center[ 0 ];
        float_t const y = p[ 1 ] - _ui.center[ 1 ];
        float_t const z = p[ 2 ] - _ui.center[ 2 ];
        if( _ui.shape == gyroid )
        {
            float_t const k = frequency();
            return std::sin( k * x ) * std::cos( k * y ) +
                   std::sin( k * y ) * std::cos( k * z ) +
                   std::sin( k * z ) * std::cos( k * x );
        }
        if( _ui.shape == torus )
        {
            float_t const r = std::sqrt( x * x + z * z ) - _ui.ring_radius;
            return std::sqrt( r * r + y * y ) - _ui.tube_radius;
        }
        return std::sqrt( x * x + y * y + z * z ) - _ui.radius;
    }

    void_t inspect_cell() noexcept
    {
        static constexpr int_t corners[ 8 ][ 3 ] = {
            { 0, 0, 0 }, { 0, 1, 0 }, { 1, 1, 0 }, { 1, 0, 0 },
            { 0, 0, 1 }, { 0, 1, 1 }, { 1, 1, 1 }, { 1, 0, 1 }
        };
        ImVec2 screen[ 8 ];
        float_t values[ 8 ];
        char bits[ 9 ] = {};
        unsigned int mask = 0;
        float_t const h = 2.0f / float_t( _ui.cells );
        auto const * viewport = ImGui::GetMainViewport();
        for( int_t i = 0; i < 8; ++i )
        {
            vec3_t p;
            for( int_t j = 0; j < 3; ++j )
                p[ j ] = float_t( _ui.cell[ j ] + corners[ i ][ j ] ) * h - 1.0f;
            values[ i ] = reference_value( p );
            bool_t const outside = values[ i ] >= _ui.iso[ _ui.shape ];
            bits[ i ] = outside ? '1' : '0';
            if( outside ) mask |= 1u << ( 7 - i );

            auto const clip = _vp * vec4_t( p, 1.0f );
            screen[ i ] = ImVec2( viewport->Pos.x + ( 1.0f + clip[ 0 ] ) * viewport->Size.x * 0.5f,
                viewport->Pos.y + ( 1.0f - clip[ 1 ] ) * viewport->Size.y * 0.5f );
        }

        // Keep the outline visible even when the cell itself was discarded.
        auto * draw = ImGui::GetBackgroundDrawList();
        auto const edge = IM_COL32( 255, 224, 96, 235 );
        for( int_t i = 0; i < 4; ++i )
        {
            int_t const j = ( i + 1 ) % 4;
            draw->AddLine( screen[ i ], screen[ j ], edge, 2.0f );
            draw->AddLine( screen[ i + 4 ], screen[ j + 4 ], edge, 2.0f );
            draw->AddLine( screen[ i ], screen[ i + 4 ], edge, 2.0f );
        }

        bool_t const active = mask != 0 && mask != 255;
        ImGui::Text( "%u / 0x%02X  %s  %s", mask, mask, bits,
            active ? "Active" : ( mask == 0 ? "Inside" : "Outside" ) );
        if( ImGui::BeginTable( "corners", 2 ) )
        {
            ImGui::TableSetupColumn( "Front (z)" );
            ImGui::TableSetupColumn( "Back (z+1)" );
            ImGui::TableHeadersRow();
            for( int_t row = 0; row < 4; ++row )
            {
                ImGui::TableNextRow();
                for( int_t side = 0; side < 2; ++side )
                {
                    ImGui::TableSetColumnIndex( side );
                    int_t const i = row + 4 * side;
                    ImVec4 const color = bits[ i ] == '1' ? ImVec4( 1, 0.76f, 0.42f, 1 )
                                                         : ImVec4( 0.34f, 0.89f, 0.86f, 1 );
                    ImGui::TextColored( color, "%d: %+.4f  [%c]", i, values[ i ], bits[ i ] );
                }
            }
            ImGui::EndTable();
        }
        ImGui::BeginDisabled( !active );
        if( ImGui::Button( "Filter by this mask" ) ) _ui.mask = int_t( mask );
        ImGui::EndDisabled();
    }

  public:

    active_cells( bool_t d3d, bool_t smoke, bool_t * passed ) noexcept
        : _d3d( d3d ), _smoke( smoke ), _passed( passed )
    {
    }

    void_t on_init() noexcept override
    {
        _start = std::chrono::steady_clock::now();
        motor::application::window_info_t wi;
        wi.window_name = _d3d ? "motor | Active cells | D3D11" : "motor | Active cells | GL4";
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

        // The same ID-only domain drives the two streamout passes.
        gfx::vertex_buffer_t vb;
        vb.add_layout_element(
            gfx::vertex_attribute::position, gfx::type::tfloat, gfx::type_struct::vec1 );
        vb.resize( cube( max_cells + 1 ) ).update< float_t >( []( float_t * data, size_t n ) {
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
        _samples = make_buffer( "samples", cube( max_cells + 1 ) );
        _active = make_buffer( "active_cells", cube( max_cells ) );

        _density = make_pass( "sample_field", density_shader );
        _classify = make_pass( "find_active_cells", classify_shader );
        _display = make_pass( "draw_active_cells", display_shader, true );
        _classify->borrow_variable_set( 0 ).vs->array_variable_streamout( "u_samples" )
            ->set( "samples" );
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
        fe->configure< gfx::streamout_object_t >( &_active );
        for( auto * shader : { _density, _classify, _display } )
            fe->configure< gfx::msl_object_t >( shader );
    }

    void_t on_render( window_id_t const, frontend_t fe, render_data_in_t ) noexcept override
    {
        for( auto * shader : { _density, _classify, _display } )
        {
            auto const status = fe->decode( shader );
            if( _smoke && status.second == gfx::result::failed )
            {
                motor::log::global_t::error( "[active cells] shader failed: " + shader->name() );
                close();
                return;
            }
            if( status.first != gfx::object_state::ready || status.second != gfx::result::ok )
                return;
        }

        gfx::gen4::backend_t::render_detail_t draw;
        fe->push( &_state );

        // 1. Sample all lattice points, including the upper boundary.
        draw.num_elems = cube( _ui.cells + 1 );
        fe->use( &_samples );
        fe->render( _density, draw );
        fe->unuse( gfx::gen4::backend::unuse_type::streamout );

        // 2. Visit N^3 cells. The geometry shader emits zero or one record per cell.
        draw.num_elems = cube( _ui.cells );
        fe->use( &_active );
        fe->render( _classify, draw );
        fe->unuse( gfx::gen4::backend::unuse_type::streamout );

        // 3. Use both the captured vertices and the GPU's primitive count.
        gfx::gen4::backend_t::render_detail_t feedback;
        feedback.feed_from_streamout = true;
        feedback.use_streamout_count = true;
        fe->render( _display, feedback );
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
        if( ImGui::Begin( "Active cells", nullptr,
                ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoResize ) )
        {
            ImGui::TextDisabled( "%zu samples | %zu cells", cube( _ui.cells + 1 ), cube( _ui.cells ) );
            ImGui::BeginDisabled( _smoke );
            ImGui::PushItemWidth( 178.0f );
            ImGui::SeparatorText( "Density field" );
            ImGui::Combo( "Shape", &_ui.shape, "Sphere\0Torus\0Gyroid\0" );
            int_t const previous = _ui.cells;
            if( ImGui::SliderInt(
                    "Cells", &_ui.cells, 4, max_cells, "%d", ImGuiSliderFlags_AlwaysClamp ) )
            {
                for( auto & index : _ui.cell )
                    index = ( 2 * index + 1 ) * _ui.cells / ( 2 * previous );
            }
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

            ImGui::SeparatorText( "Active cells" );
            ImGui::Combo( "View", &_ui.view, "Surface\0Cutaway\0Slice\0" );
            if( _ui.view != 0 )
            {
                ImGui::RadioButton( "X", &_ui.axis, 0 );
                ImGui::SameLine();
                ImGui::RadioButton( "Y", &_ui.axis, 1 );
                ImGui::SameLine();
                ImGui::RadioButton( "Z", &_ui.axis, 2 );
                ImGui::SliderInt( "Layer", &_ui.cell[ _ui.axis ], 0, _ui.cells - 1, "%d",
                    ImGuiSliderFlags_AlwaysClamp );
            }
            ImGui::SliderFloat(
                "Cube size", &_ui.size, 0.1f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp );
            ImGui::SliderFloat(
                "Zoom", &_ui.zoom, 0.5f, 3.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp );
            ImGui::SliderInt( "Mask", &_ui.mask, 0, 254, "%d",
                ImGuiSliderFlags_AlwaysClamp );
            ImGui::SameLine();
            if( ImGui::SmallButton( "All" ) ) _ui.mask = 0;
            ImGui::TextColored( ImVec4( 0.2f, 0.58f, 1, 1 ), "1 inside" );
            ImGui::SameLine();
            ImGui::TextColored( ImVec4( 0.19f, 0.91f, 0.78f, 1 ), "4 inside" );
            ImGui::SameLine();
            ImGui::TextColored( ImVec4( 1, 0.46f, 0.18f, 1 ), "7 inside" );

            ImGui::Separator();
            ImGui::Checkbox( "Inspect cell (CPU reference)", &_ui.inspect );
            if( _ui.inspect )
            {
                ImGui::SliderInt3( "Cell XYZ", _ui.cell, 0, _ui.cells - 1, "%d",
                    ImGuiSliderFlags_AlwaysClamp );
                inspect_cell();
            }
            ImGui::PopItemWidth();
            ImGui::Separator();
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
            _ui.cells = 64;
        }
        if( _draws == 120 )
        {
            _ui.view = 1;
            _ui.axis = 0;
            _ui.cells = 32;
        }
        if( _draws == 180 )
        {
            _ui.shape = gyroid;
            _ui.view = 2;
            _ui.axis = 1;
            _ui.center[ 0 ] = 0.25f;
        }
        if( _draws == 240 )
        {
            _ui = settings{};
            _ui.mask = 15;
        }
        if( _draws == 300 )
        {
            *_passed = true;
            motor::log::global_t::status( "[active cells] 300 active-cell frames submitted" );
            close();
        }
    }

    void_t on_update( update_data_in_t ) noexcept override
    {
        if( _smoke && std::chrono::steady_clock::now() - _start > std::chrono::seconds( 45 ) )
        {
            motor::log::global_t::error( "[active cells] smoke timeout" );
            close();
        }
    }

    void_t on_last_frame( window_id_t const, frontend_t fe, render_data_in_t ) noexcept override
    {
        for( auto * shader : { _display, _classify, _density } )
            fe->release< gfx::msl_object_t >( shader );
        fe->release< gfx::streamout_object_t >( &_active );
        fe->release< gfx::streamout_object_t >( &_samples );
        fe->release< gfx::geometry_object_t >( &_points );
        fe->release< gfx::state_object_t >( &_state );
    }

    void_t on_shutdown() noexcept override
    {
        motor::release( motor::move( _display ) );
        motor::release( motor::move( _classify ) );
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
        motor::shared( active_cells( d3d, smoke, &passed ) ) );
    int const result = carrier->exec();
    motor::release( motor::move( carrier ) );
    motor::concurrent::global::deinit();
    motor::io::global::deinit();
    motor::profiling::global::deinit();
    motor::log::global::deinit();
    auto const remaining = motor::memory::global::dump_to_std();
    return result != 0 ? result : ( remaining != 0 || ( smoke && !passed ) ? 1 : 0 );
}
