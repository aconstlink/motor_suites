// SPDX-FileCopyrightText: 2026 Alex Link
// SPDX-License-Identifier: MIT

#include <motor/platform/global.h>
#include <motor/gfx/camera/generic_camera.h>
#include <motor/math/interpolation/interpolate.hpp>
#include <motor/graphics/frontend/gen4/frontend.hpp>
#include <motor/graphics/object/geometry_object.h>
#include <motor/graphics/object/msl_object.h>
#include <motor/graphics/object/state_object.h>
#include <motor/graphics/object/array_object.h>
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

// Same cube corners as 03_active_cells. Each row is one tetrahedron from
// Verzerrt's inner_block/stage6_1_index_buffer.tf.gs.glsl (2014).
constexpr int_t tetra[ 6 ][ 4 ] = {
    { 0, 1, 2, 4 },
    { 0, 2, 3, 4 },
    { 2, 3, 4, 7 },
    { 2, 4, 6, 7 },
    { 2, 4, 5, 6 },
    { 1, 2, 4, 5 }
};

constexpr int_t edge_ends[ 6 ][ 2 ] = {
    { 0, 1 }, { 1, 2 }, { 2, 0 }, { 0, 3 }, { 1, 3 }, { 2, 3 }
};

// Local edge IDs in triangle strip order. -1 ends the strip.
// Four entries produce triangles (0,1,2) and (2,1,3), not a quad perimeter.
constexpr int_t cases[ 16 ][ 4 ] = {
    { -1, -1, -1, -1 }, // 0000
    {  0,  2,  3, -1 }, // 0001
    {  0,  4,  1, -1 }, // 0010
    {  2,  3,  1,  4 }, // 0011
    {  2,  1,  5, -1 }, // 0100
    {  5,  3,  1,  0 }, // 0101
    {  2,  0,  5,  4 }, // 0110
    {  5,  3,  4, -1 }, // 0111
    {  5,  4,  3, -1 }, // 1000
    {  2,  5,  0,  4 }, // 1001
    {  5,  1,  3,  0 }, // 1010
    {  2,  5,  1, -1 }, // 1011
    {  2,  1,  3,  4 }, // 1100
    {  0,  1,  4, -1 }, // 1101
    {  2,  0,  3, -1 }, // 1110
    { -1, -1, -1, -1 }  // 1111
};

// Check the mapping between the two historical tables at compile time.
static_assert( [] {
    for( int_t mask = 0; mask < 16; ++mask )
    {
        int_t crossings = 0;
        for( int_t e = 0; e < 6; ++e )
        {
            auto const & ends = edge_ends[ e ];
            if( ( ( mask >> ends[ 0 ] ) ^ ( mask >> ends[ 1 ] ) ) & 1 )
                crossings |= 1 << e;
        }
        for( int_t e : cases[ mask ] )
        {
            if( e < 0 ) break;
            if( !( crossings & ( 1 << e ) ) ) return false;
            crossings ^= 1 << e;
        }
        if( crossings != 0 ) return false;
    }
    return true;
}() );

constexpr int_t triangle_count( int_t const mask ) noexcept
{
    auto const & strip = cases[ mask ];
    return strip[ 0 ] < 0 ? 0 : ( strip[ 3 ] < 0 ? 1 : 2 );
}

vec3_t corner( int_t const i ) noexcept
{
    static constexpr float_t xyz[ 8 ][ 3 ] = {
        { -1, -1, -1 }, { -1, 1, -1 }, { 1, 1, -1 }, { 1, -1, -1 },
        { -1, -1,  1 }, { -1, 1,  1 }, { 1, 1,  1 }, { 1, -1,  1 }
    };
    return vec3_t( xyz[ i ][ 0 ], xyz[ i ][ 1 ], xyz[ i ][ 2 ] );
}

ImVec4 const colors[ 6 ] = {
    { 0.17f, 0.84f, 0.75f, 1 }, { 0.29f, 0.63f, 1.00f, 1 },
    { 0.75f, 0.54f, 0.99f, 1 }, { 1.00f, 0.42f, 0.49f, 1 },
    { 1.00f, 0.69f, 0.24f, 1 }, { 0.65f, 0.86f, 0.30f, 1 }
};

// One point per tetrahedron. Input w holds the cube corner ID. In edge_point
// the four w's are signed distances in field space (density - iso). Its result
// has w=1 for a cut or w=0 for the end of the strip.
motor::sstring_t const surface_shader = R"(
config tetra_surface
{
    vertex_shader
    {
        inout vec4_t pos : position ;
        inout vec4_t b : texcoord0 ;
        inout vec4_t c : texcoord1 ;
        inout vec4_t d : texcoord2 ;
        inout vec4_t color : color ;
        data_buffer_t u_cases ;
        vec4_t u_front ;
        vec4_t u_back ;
        float_t u_iso ;
        float_t u_explode ;

        float_t density( int_t id, vec4_t front, vec4_t back )
        {
            if( id < 4 ) { return front[id] ; }
            int_t j = id - 4 ;
            return back[j] ;
        }

        int_t case_id( vec4_t values, float_t iso )
        {
            int_t mask = 0 ;
            if( values.x >= iso ) { mask = mask + 1 ; }
            if( values.y >= iso ) { mask = mask + 2 ; }
            if( values.z >= iso ) { mask = mask + 4 ; }
            if( values.w >= iso ) { mask = mask + 8 ; }
            return mask ;
        }

        vec4_t edge_point( float_t edge, vec4_t p0, vec4_t p1, vec4_t p2, vec4_t p3 )
        {
            if( edge < 0.0 ) { return vec4_t( 0.0, 0.0, 0.0, 0.0 ) ; }
            vec4_t a = p0 ;
            vec4_t b = p1 ;
            if( edge == 1.0 ) { a = p1 ; b = p2 ; }
            if( edge == 2.0 ) { a = p2 ; b = p0 ; }
            if( edge == 3.0 ) { a = p0 ; b = p3 ; }
            if( edge == 4.0 ) { a = p1 ; b = p3 ; }
            if( edge == 5.0 ) { a = p2 ; b = p3 ; }
            float_t t = a.w / ( a.w - b.w ) ;
            return vec4_t( mix( a.xyz, b.xyz, t ), 1.0 ) ;
        }

        void main()
        {
            vec4_t values ;
            values.x = density( int_t( in.pos.w ), u_front, u_back ) ;
            values.y = density( int_t( in.b.w ), u_front, u_back ) ;
            values.z = density( int_t( in.c.w ), u_front, u_back ) ;
            values.w = density( int_t( in.d.w ), u_front, u_back ) ;

            int_t mask = case_id( values, u_iso ) ;
            vec4_t strip = fetch_data( u_cases, mask ) ;
            vec3_t center = ( in.pos.xyz + in.b.xyz + in.c.xyz + in.d.xyz ) * 0.25 ;
            vec3_t shift = center * u_explode ;
            vec4_t p0 = vec4_t( in.pos.xyz + shift, values.x - u_iso ) ;
            vec4_t p1 = vec4_t( in.b.xyz + shift, values.y - u_iso ) ;
            vec4_t p2 = vec4_t( in.c.xyz + shift, values.z - u_iso ) ;
            vec4_t p3 = vec4_t( in.d.xyz + shift, values.w - u_iso ) ;

            out.pos = edge_point( strip.x, p0, p1, p2, p3 ) ;
            out.b = edge_point( strip.y, p0, p1, p2, p3 ) ;
            out.c = edge_point( strip.z, p0, p1, p2, p3 ) ;
            out.d = edge_point( strip.w, p0, p1, p2, p3 ) ;
            out.color = in.color ;
        }
    }

    geometry_shader
    {
        in points ;
        out triangles[ max_verts = 4 ] ;
        inout vec4_t pos : position ;
        in vec4_t b : texcoord0 ;
        in vec4_t c : texcoord1 ;
        in vec4_t d : texcoord2 ;
        inout vec4_t color : color ;
        mat4_t u_vp ;

        void main()
        {
            int i = 0 ;
            if( in[i].pos.w > 0.5 )
            {
                out.pos = u_vp * in[i].pos ;
                out.color = in[i].color ; emit_vertex() ;
                out.pos = u_vp * in[i].b ;
                out.color = in[i].color ; emit_vertex() ;
                out.pos = u_vp * in[i].c ;
                out.color = in[i].color ; emit_vertex() ;
                if( in[i].d.w > 0.5 )
                {
                    out.pos = u_vp * in[i].d ;
                    out.color = in[i].color ; emit_vertex() ;
                }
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

class tetra_cases : public motor::application::app
{
    static constexpr float_t panel_width = 354.0f;

    struct settings
    {
        float_t density[ 8 ] = { -1, -1, -1, -1, 1, 1, 1, 1 };
        float_t iso = 0.0f;
        float_t explode = 0.75f;
        float_t yaw = 2.43f;
        float_t pitch = 0.30f;
        float_t zoom = 1.0f;
        int_t focus = -1;
        bool_t wires = true;
        bool_t cuts = true;
        bool_t faces = true;
        bool_t labels = true;

        // 03 uses corner 0 as the MSB. Within a tetrahedron, local corner
        // 0 is the LSB, just as in the 2014 lookup table.
        int_t mask( int_t const tet ) const noexcept
        {
            int_t result = 0;
            for( int_t i = 0; i < ( tet < 0 ? 8 : 4 ); ++i )
            {
                int_t const id = tet < 0 ? 7 - i : tetra[ tet ][ i ];
                if( density[ id ] >= iso ) result |= 1 << i;
            }
            return result;
        }

        void_t set_mask( int_t const tet, int_t const value ) noexcept
        {
            for( int_t i = 0; i < ( tet < 0 ? 8 : 4 ); ++i )
            {
                int_t const id = tet < 0 ? 7 - i : tetra[ tet ][ i ];
                density[ id ] = ( value & ( 1 << i ) ) ? 1.0f : -1.0f;
            }
        }

        float_t edge_factor( int_t const a, int_t const b ) const noexcept
        {
            return ( iso - density[ a ] ) / ( density[ b ] - density[ a ] );
        }

        float_t separation() const noexcept { return focus < 0 ? explode : 0.0f; }
    } _ui;

    gfx::geometry_object_t _points;
    gfx::array_object_t _lookup;
    gfx::state_object_t _state;
    gfx::msl_object_mtr_t _surface = nullptr;
    motor::gfx::generic_camera_t _camera;
    mat4_t _vp;
    float_t _width = 1280.0f;
    float_t _height = 800.0f;
    bool_t _d3d;
    bool_t _smoke;
    bool_t * _passed;
    size_t _draws = 0;
    std::chrono::steady_clock::time_point _start;

    void_t init_surface() noexcept
    {
        struct vertex
        {
            vec4_t points[ 4 ];
            vec4_t color;
        };
        using attr = gfx::vertex_attribute;
        gfx::vertex_buffer_t vb;
        for( auto a : { attr::position, attr::texcoord0, attr::texcoord1, attr::texcoord2,
                 attr::color0 } )
            vb.add_layout_element( a, gfx::type::tfloat, gfx::type_struct::vec4 );
        vb.resize( 6 ).update< vertex >( []( vertex * data, size_t count ) {
            for( size_t t = 0; t < count; ++t )
            {
                for( int_t i = 0; i < 4; ++i )
                {
                    int_t const id = tetra[ t ][ i ];
                    data[ t ].points[ i ] = vec4_t( corner( id ), float_t( id ) );
                }
                auto const & rgb = colors[ t ];
                data[ t ].color = vec4_t( rgb.x, rgb.y, rgb.z, 1.0f );
            }
        } );
        _points = gfx::geometry_object_t( "tetrahedra", gfx::primitive_type::points, std::move( vb ) );

        gfx::data_buffer_t lut;
        lut.add_layout_element( gfx::type::tfloat, gfx::type_struct::vec4 );
        lut.resize( 16 ).update< vec4_t >( []( vec4_t * data, size_t count ) {
            for( size_t row = 0; row < count; ++row )
                for( size_t j = 0; j < 4; ++j ) data[ row ][ j ] = float_t( cases[ row ][ j ] );
        } );
        _lookup = gfx::array_object_t( "tetra_lut", std::move( lut ) );

        gfx::msl_object_t shader( "tetra_surface" );
        shader.add( gfx::msl_api_type::msl_4_0, motor::from_std( surface_shader ) );
        shader.link_geometry( "tetrahedra" );
        shader.add_empty_variable_set();
        shader.borrow_variable_set( 0 ).vs->array_variable( "u_cases" )->set( "tetra_lut" );
        _surface = motor::shared( std::move( shader ) );
    }

    void_t update_variables() noexcept
    {
        vec3_t const eye( std::sin( _ui.yaw ) * std::cos( _ui.pitch ), std::sin( _ui.pitch ),
            std::cos( _ui.yaw ) * std::cos( _ui.pitch ) );
        float_t const panel = _width > panel_width * 2.0f ? panel_width + 24.0f : 0.0f;
        float_t const span = 3.85f + 1.35f * _ui.separation();
        float_t const units = span / ( std::min( _width - panel, _height ) * _ui.zoom );
        _camera.make_orthographic( _width * units, _height * units, 0.1f, 20.0f );
        _camera.look_at( eye * 8.0f, vec3_t( 0, 1, 0 ), vec3_t( 0.0f ) );
        auto proj = _camera.get_proj_matrix();
        proj[ 3 ] = panel / _width;
        _vp = proj * _camera.get_view_matrix();

        auto * vars = _surface->borrow_variable_set( 0 ).vs;
        auto const & d = _ui.density;
        vars->data_variable< vec4_t >( "u_front" )->set( vec4_t( d[ 0 ], d[ 1 ], d[ 2 ], d[ 3 ] ) );
        vars->data_variable< vec4_t >( "u_back" )->set( vec4_t( d[ 4 ], d[ 5 ], d[ 6 ], d[ 7 ] ) );
        vars->data_variable< float_t >( "u_iso" )->set( _ui.iso );
        vars->data_variable< float_t >( "u_explode" )->set( _ui.separation() );
        vars->data_variable< mat4_t >( "u_vp" )->set( _vp );
    }

    ImVec2 project( vec3_t const & p ) const noexcept
    {
        auto const * v = ImGui::GetMainViewport();
        auto const clip = _vp * vec4_t( p, 1.0f );
        return ImVec2( v->Pos.x + ( 1.0f + clip[ 0 ] ) * v->Size.x * 0.5f,
            v->Pos.y + ( 1.0f - clip[ 1 ] ) * v->Size.y * 0.5f );
    }

    static void_t label( ImDrawList * draw, ImVec2 p, char prefix, int_t id, ImU32 color ) noexcept
    {
        char const text[] = { prefix, char( '0' + id ), '\0' };
        auto const size = ImGui::CalcTextSize( text );
        p.x -= size.x * 0.5f;
        p.y -= size.y * 0.5f;
        draw->AddRectFilled( ImVec2( p.x - 3, p.y - 2 ), ImVec2( p.x + size.x + 3, p.y + size.y + 2 ),
            IM_COL32( 12, 16, 23, 235 ), 3.0f );
        draw->AddText( p, color, text );
    }

    // Only the inspection overlay needs CPU positions. The surface itself
    // is classified, interpolated and drawn independently in MSL.
    void_t draw_overlay() const noexcept
    {
        auto * draw = ImGui::GetBackgroundDrawList();
        bool_t const single = _ui.focus >= 0;
        bool_t const joined = _ui.separation() == 0.0f;
        auto const ink = IM_COL32( 9, 14, 23, 235 );
        auto const gold = IM_COL32( 255, 232, 123, 255 );
        bool_t marked[ 8 ] = {};
        // Keep shared corner labels above the cuts and wires of all six tetrahedra.
        draw->ChannelsSplit( 3 );
        for( int_t t = 0; t < 6; ++t )
        {
            if( single && t != _ui.focus ) continue;
            auto const & ids = tetra[ t ];
            vec3_t center( 0.0f );
            for( int_t id : ids ) center += corner( id ) * 0.25f;
            auto const shift = center * _ui.separation();
            ImVec2 points[ 4 ];
            for( int_t i = 0; i < 4; ++i ) points[ i ] = project( corner( ids[ i ] ) + shift );

            if( _ui.wires )
            {
                draw->ChannelsSetCurrent( 0 );
                ImVec4 tint = colors[ t ];
                tint.w = joined && !single ? 0.30f : 0.77f;
                auto const line = ImGui::ColorConvertFloat4ToU32( tint );
                for( auto const & ends : edge_ends )
                    draw->AddLine( points[ ends[ 0 ] ], points[ ends[ 1 ] ], line, 2.0f );
                draw->ChannelsSetCurrent( 2 );
                for( int_t i = 0; i < 4; ++i )
                {
                    int_t const id = ids[ i ];
                    if( joined && marked[ id ] ) continue;
                    marked[ id ] = true;
                    auto const color = _ui.density[ id ] >= _ui.iso ?
                        IM_COL32( 255, 160, 92, 255 ) : IM_COL32( 97, 217, 255, 255 );
                    auto const p = points[ i ];
                    draw->AddCircleFilled( p, 6, ink );
                    draw->AddCircleFilled( p, 4, color );
                    if( _ui.labels && joined )
                        label( draw, ImVec2( p.x, p.y - 18 ), 'C', id, color );
                }
            }

            if( _ui.labels && !joined )
            {
                draw->ChannelsSetCurrent( 2 );
                label( draw, project( center * 1.55f + shift ), 'T', t,
                    ImGui::ColorConvertFloat4ToU32( colors[ t ] ) );
            }

            if( !_ui.cuts ) continue;
            draw->ChannelsSetCurrent( 1 );
            auto const & strip = cases[ _ui.mask( t ) ];
            ImVec2 cuts[ 4 ];
            int_t count = 0;
            for( int_t e : strip )
            {
                if( e < 0 ) break;
                int_t const a = ids[ edge_ends[ e ][ 0 ] ];
                int_t const b = ids[ edge_ends[ e ][ 1 ] ];
                float_t const factor = _ui.edge_factor( a, b );
                auto const hit = motor::math::interpolation< vec3_t >::linear(
                    corner( a ), corner( b ), factor );
                cuts[ count++ ] = project( hit + shift );
            }
            if( count == 0 ) continue;
            draw->AddTriangle( cuts[ 0 ], cuts[ 1 ], cuts[ 2 ], ink, 2.0f );
            if( count == 4 ) draw->AddTriangle( cuts[ 2 ], cuts[ 1 ], cuts[ 3 ], ink, 2.0f );
            for( int_t i = 0; i < count; ++i )
            {
                auto const p = cuts[ i ];
                draw->AddCircleFilled( p, 5, ink );
                draw->AddCircleFilled( p, 3.5f, gold );
                if( single && _ui.labels )
                    label( draw, ImVec2( p.x, p.y + 17 ), 'E', strip[ i ], gold );
            }
        }
        draw->ChannelsMerge();
    }

    void_t density_controls() noexcept
    {
        ImGui::SeparatorText( "Corner densities" );
        if( ImGui::Button( "Plane" ) ) { _ui.iso = 0.0f; _ui.set_mask( -1, 0x0F ); }
        ImGui::SameLine();
        if( ImGui::Button( "Corner" ) ) { _ui.iso = 0.0f; _ui.set_mask( -1, 0x7F ); }
        ImGui::SameLine();
        if( ImGui::Button( "Saddle" ) ) { _ui.iso = 0.0f; _ui.set_mask( -1, 0x5A ); }
        ImGui::SameLine();
        if( ImGui::Button( "Invert" ) )
        {
            for( auto & d : _ui.density ) d = -d;
            _ui.iso = -_ui.iso;
        }
        int_t mask = _ui.mask( -1 );
        if( ImGui::SliderInt( "Cube mask", &mask, 0, 255, "%d", ImGuiSliderFlags_AlwaysClamp ) )
            _ui.set_mask( -1, mask );
        ImGui::SliderFloat( "Iso level", &_ui.iso, -0.99f, 0.99f, "%.2f",
            ImGuiSliderFlags_AlwaysClamp );

        if( ImGui::BeginTable( "Densities", 2 ) )
        {
            ImGui::TableSetupColumn( "Front (z-)" );
            ImGui::TableSetupColumn( "Back (z+)" );
            ImGui::TableHeadersRow();
            for( int_t i = 0; i < 8; ++i )
            {
                ImGui::TableNextColumn();
                int_t const id = i / 2 + ( i % 2 ) * 4;
                ImGui::PushID( id );
                auto const color = _ui.density[ id ] >= _ui.iso ?
                    ImVec4( 1, 0.63f, 0.36f, 1 ) : ImVec4( 0.38f, 0.85f, 1, 1 );
                ImGui::TextColored( color, "C%d", id );
                ImGui::SameLine();
                ImGui::SetNextItemWidth( -1 );
                ImGui::SliderFloat( "##value", &_ui.density[ id ], -1.0f, 1.0f, "%+.3f",
                    ImGuiSliderFlags_AlwaysClamp );
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
    }

    void_t case_table() noexcept
    {
        ImGui::SeparatorText( "Tetrahedra" );
        if( ImGui::BeginTable( "Cases", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp ) )
        {
            ImGui::TableSetupColumn( "Tet" );
            ImGui::TableSetupColumn( "Corners" );
            ImGui::TableSetupColumn( "Case" );
            ImGui::TableSetupColumn( "Edges" );
            ImGui::TableSetupColumn( "Tris" );
            ImGui::TableHeadersRow();
            for( int_t t = 0; t < 6; ++t )
            {
                auto const & ids = tetra[ t ];
                int_t const mask = _ui.mask( t );
                auto const & strip = cases[ mask ];
                int_t const tris = triangle_count( mask );
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex( 0 );
                ImGui::PushStyleColor( ImGuiCol_Text, colors[ t ] );
                char const name[] = { 'T', char( '0' + t ), '\0' };
                if( ImGui::Selectable( name, _ui.focus == t, ImGuiSelectableFlags_SpanAllColumns ) )
                    _ui.focus = _ui.focus == t ? -1 : t;
                ImGui::PopStyleColor();
                ImGui::TableSetColumnIndex( 1 );
                ImGui::Text( "%d %d %d %d", ids[ 0 ], ids[ 1 ], ids[ 2 ], ids[ 3 ] );
                ImGui::TableSetColumnIndex( 2 );
                ImGui::Text( "%d%d%d%d (%d)", ( mask >> 3 ) & 1, ( mask >> 2 ) & 1,
                    ( mask >> 1 ) & 1, mask & 1, mask );
                ImGui::TableSetColumnIndex( 3 );
                if( tris == 0 ) ImGui::TextDisabled( "-" );
                else if( tris == 1 ) ImGui::Text( "%d %d %d", strip[ 0 ], strip[ 1 ], strip[ 2 ] );
                else ImGui::Text( "%d %d %d %d", strip[ 0 ], strip[ 1 ], strip[ 2 ], strip[ 3 ] );
                ImGui::TableSetColumnIndex( 4 );
                ImGui::Text( "%d", tris );
            }
            ImGui::EndTable();
        }
        if( _ui.focus < 0 ) return;

        int_t local = _ui.mask( _ui.focus );
        if( ImGui::SliderInt( "Local case", &local, 0, 15, "%d", ImGuiSliderFlags_AlwaysClamp ) )
            _ui.set_mask( _ui.focus, local );
        auto const & ids = tetra[ _ui.focus ];
        for( int_t e : cases[ local ] )
        {
            if( e < 0 ) break;
            int_t const a = ids[ edge_ends[ e ][ 0 ] ];
            int_t const b = ids[ edge_ends[ e ][ 1 ] ];
            float_t const factor = _ui.edge_factor( a, b );
            ImGui::Text( "E%d   C%d -> C%d    t = %.3f", e, a, b, factor );
        }
    }

  public:

    tetra_cases( bool_t d3d, bool_t smoke, bool_t * passed ) noexcept
        : _d3d( d3d ), _smoke( smoke ), _passed( passed )
    {
    }

    void_t on_init() noexcept override
    {
        _start = std::chrono::steady_clock::now();
        motor::application::window_info_t wi;
        wi.window_name = _d3d ? "motor | Tetra cases | D3D11" : "motor | Tetra cases | GL4";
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

        init_surface();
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
        _state = gfx::state_object_t( "tetra_state" );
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
        fe->configure< gfx::array_object_t >( &_lookup );
        fe->configure< gfx::msl_object_t >( _surface );
    }

    void_t on_render( window_id_t const, frontend_t fe, render_data_in_t ) noexcept override
    {
        auto const status = fe->decode( _surface );
        if( status.second == gfx::result::failed )
        {
            motor::log::global_t::error( "[tetra cases] shader failed" );
            close();
            return;
        }
        if( status.first != gfx::object_state::ready || status.second != gfx::result::ok ) return;

        gfx::gen4::backend_t::render_detail_t draw;
        draw.start = _ui.focus < 0 ? 0 : _ui.focus;
        draw.num_elems = _ui.focus < 0 ? 6 : 1;
        fe->push( &_state );
        if( _ui.faces ) fe->render( _surface, draw );
        fe->pop( gfx::gen4::backend::pop_type::render_state );
        ++_draws;
    }

    bool_t on_tool( window_id_t const, tool_data_ref_t ) noexcept override
    {
        // Use the same settings as the submitted draw before applying UI changes.
        draw_overlay();
        auto const & io = ImGui::GetIO();
        if( !io.WantCaptureMouse && !_smoke )
        {
            if( ImGui::IsMouseDragging( ImGuiMouseButton_Left ) )
            {
                _ui.yaw -= io.MouseDelta.x * 0.008f;
                _ui.pitch = std::clamp( _ui.pitch + io.MouseDelta.y * 0.008f, -1.53f, 1.53f );
            }
            _ui.zoom = std::clamp( _ui.zoom * std::pow( 1.1f, io.MouseWheel ), 0.5f, 3.0f );
        }

        ImGui::SetNextWindowPos( ImVec2( 12, 12 ), ImGuiCond_FirstUseEver );
        ImGui::SetNextWindowSize( ImVec2( panel_width, 0 ) );
        ImGui::SetNextWindowSizeConstraints( ImVec2( 0, 0 ),
            ImVec2( panel_width, std::max( 100.0f, io.DisplaySize.y - 24.0f ) ) );
        if( ImGui::Begin( "Marching tetrahedra", nullptr,
                ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoResize ) )
        {
            ImGui::BeginDisabled( _smoke );
            ImGui::PushItemWidth( 208.0f );
            int_t total = 0;
            for( int_t t = 0; t < 6; ++t ) total += triangle_count( _ui.mask( t ) );
            ImGui::Text( "Cube 0x%02X  |  %d tris", unsigned( _ui.mask( -1 ) ), total );
            ImGui::SameLine();
            ImGui::BeginDisabled( _ui.focus < 0 );
            if( ImGui::Button( "All six" ) ) _ui.focus = -1;
            ImGui::EndDisabled();
            ImGui::SameLine();
            if( ImGui::Button( "Reset" ) ) _ui = settings{};
            ImGui::BeginDisabled( _ui.focus >= 0 );
            ImGui::SliderFloat( "Explode", &_ui.explode, 0.0f, 3.0f, "%.2f",
                ImGuiSliderFlags_AlwaysClamp );
            ImGui::EndDisabled();
            ImGui::SliderFloat( "Zoom", &_ui.zoom, 0.5f, 3.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp );
            ImGui::Checkbox( "Wire", &_ui.wires );
            ImGui::SameLine();
            ImGui::Checkbox( "Cuts", &_ui.cuts );
            ImGui::SameLine();
            ImGui::Checkbox( "Faces", &_ui.faces );
            ImGui::SameLine();
            ImGui::Checkbox( "Labels", &_ui.labels );
            density_controls();
            case_table();
            ImGui::PopItemWidth();
            ImGui::EndDisabled();
        }
        ImGui::End();
        return true;
    }

    void_t on_frame_done() noexcept override
    {
        if( !_smoke ) return;
        if( _draws < 100 ) _ui.explode = float_t( _draws ) * 0.025f;
        else if( _draws < 292 )
        {
            int_t const test = int_t( _draws - 100 ) / 2;
            _ui.focus = test / 16;
            _ui.set_mask( _ui.focus, test % 16 );
        }
        else if( _draws == 292 ) _ui = settings{};
        else if( _draws == 300 )
        {
            *_passed = true;
            motor::log::global_t::status( "[tetra cases] 300 frames submitted" );
            close();
        }
    }

    void_t on_update( update_data_in_t ) noexcept override
    {
        if( _smoke && std::chrono::steady_clock::now() - _start > std::chrono::seconds( 45 ) )
        {
            motor::log::global_t::error( "[tetra cases] smoke timeout" );
            close();
        }
    }

    void_t on_last_frame( window_id_t const, frontend_t fe, render_data_in_t ) noexcept override
    {
        fe->release< gfx::msl_object_t >( _surface );
        fe->release< gfx::array_object_t >( &_lookup );
        fe->release< gfx::geometry_object_t >( &_points );
        fe->release< gfx::state_object_t >( &_state );
    }

    void_t on_shutdown() noexcept override
    {
        motor::release( motor::move( _surface ) );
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
        motor::shared( tetra_cases( d3d, smoke, &passed ) ) );
    int const result = carrier->exec();
    motor::release( motor::move( carrier ) );
    motor::concurrent::global::deinit();
    motor::io::global::deinit();
    motor::profiling::global::deinit();
    motor::log::global::deinit();
    auto const remaining = motor::memory::global::dump_to_std();
    return result != 0 ? result : ( remaining != 0 || ( smoke && !passed ) ? 1 : 0 );
}
