// SPDX-FileCopyrightText: 2026 Alex Link
// SPDX-License-Identifier: MIT

#include <motor/platform/global.h>
#include <motor/gfx/camera/generic_camera.h>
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

// Both passes use the same lattice: id = x * side^2 + y * side + z.
// N cells span [-1,1] with N+1 samples per axis, including both endpoints.
motor::sstring_t const lattice = R"(
    int_t idx = vid ;
    int_t xy = idx / u_side ;
    int_t x = xy / u_side ;
    int_t y = xy - x * u_side ;
    int_t z = idx - xy * u_side ;
    vec3_t ijk = vec3_t( float_t( x ), float_t( y ), float_t( z ) ) ;
    vec3_t p = ijk * ( 2.0 / float_t( u_side - 1 ) ) - vec3_t( 1.0, 1.0, 1.0 ) ;
)";

// Stage 1: one vec4 per sample, including the air outside the sphere.
// Keep the signed distance independent of the selected iso level.
motor::sstring_t const density_shader = R"(
config sample_field
{
    vertex_shader
    {
        uint_t vid : vertex_id ;
        int_t u_side ;
        vec4_t u_sphere ;
        float_t u_iso ;
        out vec4_t pos : position ;

        void main()
        {
)" + lattice + R"(
            float_t d = length( p - u_sphere.xyz ) - u_sphere.w ;
            float_t depth = u_iso - d ;
            float_t material_id = 0.0 ;
            if( depth > 0.0 ) { material_id = 1.0 ; }
            if( depth > u_sphere.w * 0.24 ) { material_id = 2.0 ; }
            if( depth > u_sphere.w * 0.60 ) { material_id = 3.0 ; }
            out.pos = vec4_t( d, material_id, 0.0, 0.0 ) ;
        }
    }
}
)";

// Debug pass only: read the actual streamout buffer, never re-evaluate the sphere.
motor::sstring_t const display_shader = R"(
config display_field
{
    vertex_shader
    {
        uint_t vid : vertex_id ;
        int_t u_side ;
        data_buffer_t u_samples ;
        vec4_t u_section ;
        vec4_t u_view ;
        out vec4_t pos : position ;
        out vec4_t color : color ;

        void main()
        {
)" + lattice + R"(
            vec4_t voxel = fetch_data( u_samples, idx ) ;
            float_t d = voxel.x - u_view.x ;
            float_t layer = dot( ijk, u_section.xyz ) - u_section.w ;
            float_t visible = 1.0 ;
            if( u_view.y < 1.5 && d >= 0.0 ) { visible = 0.0 ; }
            if( u_view.y == 1.0 && layer > 0.0 ) { visible = 0.0 ; }
            if( u_view.y == 2.0 && abs( layer ) > 0.5 ) { visible = 0.0 ; }

            vec3_t rgb = vec3_t( 0.12, 0.18, 0.27 ) ;
            if( u_view.z > 0.5 )
            {
                if( voxel.y > 0.5 ) { rgb = vec3_t( 0.19, 0.84, 0.73 ) ; }
                if( voxel.y > 1.5 ) { rgb = vec3_t( 1.0, 0.62, 0.21 ) ; }
                if( voxel.y > 2.5 ) { rgb = vec3_t( 1.0, 0.26, 0.26 ) ; }
            }
            else
            {
                vec3_t surface = vec3_t( 0.38, 0.96, 0.92 ) ;
                float_t t = clamp( -d / u_view.w, 0.0, 1.0 ) ;
                rgb = mix( surface, vec3_t( 0.20, 0.43, 0.99 ), min( t * 2.0, 1.0 ) ) ;
                rgb = mix( rgb, vec3_t( 1.0, 0.38, 0.55 ), max( t * 2.0 - 1.0, 0.0 ) ) ;
                if( d >= 0.0 )
                {
                    rgb = mix( vec3_t( 0.97, 0.76, 0.33 ), vec3_t( 0.10, 0.15, 0.22 ),
                        clamp( d / u_view.w * 2.0, 0.0, 1.0 ) ) ;
                }
            }
            out.pos = vec4_t( p, 1.0 ) ;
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

                    float_t light = 0.64 + dot( normal, vec3_t( -0.17, 0.36, 0.18 ) ) ;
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

class density_field : public motor::application::app
{
    static constexpr int_t max_cells = 64;
    static constexpr float_t panel_width = 300.0f;

    struct settings
    {
        int_t cells = 32;
        float_t center[ 3 ] = {};
        float_t radius = 0.80f;
        float_t iso = 0.0f;
        int_t view = 1; // volume, cutaway, slice
        int_t axis = 2;
        int_t layer = 16;
        int_t color = 0;
        float_t size = 0.88f;
        float_t yaw = -0.62f;
        float_t pitch = 0.36f;
        float_t zoom = 1.0f;
    } _ui;

    gfx::geometry_object_t _points;
    gfx::streamout_object_t _samples;
    gfx::state_object_t _state;
    gfx::msl_object_mtr_t _density = nullptr;
    gfx::msl_object_mtr_t _display = nullptr;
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

    void_t update_variables() noexcept
    {
        auto * field = _density->borrow_variable_set( 0 ).vs;
        field->data_variable< int_t >( "u_side" )->set( _ui.cells + 1 );
        field->data_variable< vec4_t >( "u_sphere" )
            ->set( vec4_t( _ui.center[ 0 ], _ui.center[ 1 ], _ui.center[ 2 ], _ui.radius ) );
        field->data_variable< float_t >( "u_iso" )->set( _ui.iso );

        vec4_t section( 0.0f, 0.0f, 0.0f, float_t( _ui.layer ) );
        section[ _ui.axis ] = 1.0f;
        auto * display = _display->borrow_variable_set( 0 ).vs;
        display->data_variable< int_t >( "u_side" )->set( _ui.cells + 1 );
        display->data_variable< vec4_t >( "u_section" )->set( section );
        display->data_variable< vec4_t >( "u_view" )
            ->set( vec4_t( _ui.iso, float_t( _ui.view ), float_t( _ui.color ), _ui.radius ) );
        display->data_variable< float_t >( "u_extent" )->set( _ui.size / float_t( _ui.cells ) );
        display->data_variable< mat4_t >( "u_vp" )->set( view_projection() );
    }

  public:

    density_field( bool_t d3d, bool_t smoke, bool_t * passed ) noexcept
        : _d3d( d3d ), _smoke( smoke ), _passed( passed )
    {
    }

    void_t on_init() noexcept override
    {
        _start = std::chrono::steady_clock::now();
        motor::application::window_info_t wi;
        wi.window_name = _d3d ? "motor | Density field | D3D11" : "motor | Density field | GL4";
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

        // Geometry only supplies the draw range. Both vertex shaders use vertex_id.
        gfx::vertex_buffer_t vb;
        vb.add_layout_element(
            gfx::vertex_attribute::position, gfx::type::tfloat, gfx::type_struct::vec1 );
        vb.resize( sample_count( max_cells ) ).update< float_t >( []( float_t * data, size_t n ) {
            std::fill_n( data, n, 0.0f );
        } );
        _points = gfx::geometry_object_t( "lattice", gfx::primitive_type::points, std::move( vb ) );

        gfx::vertex_buffer_t layout;
        layout.add_layout_element(
            gfx::vertex_attribute::position, gfx::type::tfloat, gfx::type_struct::vec4 );
        _samples = gfx::streamout_object_t( "samples", std::move( layout ) );
        _samples.resize( sample_count( max_cells ) );

        _density = motor::shared( gfx::msl_object_t( "sample_field" ) );
        _density->add( gfx::msl_api_type::msl_4_0, motor::from_std( density_shader ) );
        // The streamout is the write target (fe->use), not a second vertex source.
        _density->link_geometry( "lattice" );
        _density->add_empty_variable_set();

        _display = motor::shared( gfx::msl_object_t( "display_field" ) );
        _display->add( gfx::msl_api_type::msl_4_0, motor::from_std( display_shader ) );
        _display->link_geometry( "lattice" );
        _display->add_empty_variable_set();
        _display->borrow_variable_set( 0 )
            .vs->array_variable_streamout( "u_samples" )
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
        fe->configure< gfx::msl_object_t >( _density );
        fe->configure< gfx::msl_object_t >( _display );
    }

    void_t on_render( window_id_t const, frontend_t fe, render_data_in_t ) noexcept override
    {
        for( auto * shader : { _density, _display } )
        {
            auto const status = fe->decode( shader );
            if( _smoke && status.second == gfx::result::failed )
            {
                motor::log::global_t::error( "[density] shader failed: " + shader->name() );
                close();
                return;
            }
            if( status.first != gfx::object_state::ready || status.second != gfx::result::ok )
                return;
        }

        // No compaction: exactly one captured sample per lattice point.
        gfx::gen4::backend_t::render_detail_t draw;
        draw.num_elems = sample_count( _ui.cells );
        fe->push( &_state );
        fe->use( &_samples );
        fe->render( _density, draw );
        fe->unuse( gfx::gen4::backend::unuse_type::streamout );
        fe->render( _display, draw );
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
        if( ImGui::Begin( "Density field", nullptr,
                ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoResize ) )
        {
            ImGui::Text( "%d x %d x %d cells", _ui.cells, _ui.cells, _ui.cells );
            ImGui::TextDisabled( "%zu samples  |  %.1f KiB", sample_count( _ui.cells ),
                double( sample_count( _ui.cells ) * sizeof( vec4_t ) ) / 1024.0 );
            ImGui::BeginDisabled( _smoke );
            ImGui::PushItemWidth( 178.0f );
            ImGui::SeparatorText( "Sphere" );
            int_t const previous = _ui.cells;
            if( ImGui::SliderInt(
                    "Cells", &_ui.cells, 4, max_cells, "%d", ImGuiSliderFlags_AlwaysClamp ) )
                _ui.layer =
                    int_t( std::round( float_t( _ui.layer * _ui.cells ) / float_t( previous ) ) );
            ImGui::SliderFloat3( "Center", _ui.center, -1.0f, 1.0f, "%.2f" );
            ImGui::SliderFloat(
                "Radius", &_ui.radius, 0.05f, 1.5f, "%.3f", ImGuiSliderFlags_AlwaysClamp );
            ImGui::SliderFloat( "Iso level", &_ui.iso, -0.5f, 0.5f, "%.3f" );

            ImGui::SeparatorText( "Display" );
            ImGui::RadioButton( "Density", &_ui.color, 0 );
            ImGui::SameLine();
            ImGui::RadioButton( "Material ID", &_ui.color, 1 );
            ImGui::Combo( "View", &_ui.view, "Volume\0Cutaway\0Slice\0" );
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
            if( _ui.color == 0 )
            {
                ImGui::TextColored( ImVec4( 0.38f, 0.96f, 0.92f, 1 ), "Inside" );
                ImGui::SameLine();
                ImGui::TextColored( ImVec4( 0.97f, 0.76f, 0.33f, 1 ), "Outside" );
            }
            else
            {
                ImGui::TextDisabled( "0 Air" );
                ImGui::SameLine();
                ImGui::TextColored( ImVec4( 0.19f, 0.84f, 0.73f, 1 ), "1 Shell" );
                ImGui::SameLine();
                ImGui::TextColored( ImVec4( 1, 0.62f, 0.21f, 1 ), "2 Mantle" );
                ImGui::SameLine();
                ImGui::TextColored( ImVec4( 1, 0.26f, 0.26f, 1 ), "3 Core" );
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
            _ui.view = 0;
            _ui.color = 1;
            _ui.cells = 64;
        }
        if( _draws == 120 )
        {
            _ui.view = 2;
            _ui.axis = 0;
            _ui.cells = 32;
        }
        if( _draws == 180 )
        {
            _ui.axis = 1;
            _ui.color = 0;
            _ui.center[ 0 ] = 0.25f;
        }
        if( _draws == 240 )
        {
            _ui.axis = 2;
            _ui.layer = 8;
            _ui.cells = 16;
            _ui.iso = -0.15f;
        }
        if( _draws == 300 )
        {
            *_passed = true;
            motor::log::global_t::status( "[density] 300 sample/display pairs submitted" );
            close();
        }
    }

    void_t on_update( update_data_in_t ) noexcept override
    {
        if( _smoke && std::chrono::steady_clock::now() - _start > std::chrono::seconds( 45 ) )
        {
            motor::log::global_t::error( "[density] smoke timeout" );
            close();
        }
    }

    void_t on_last_frame( window_id_t const, frontend_t fe, render_data_in_t ) noexcept override
    {
        fe->release< gfx::msl_object_t >( _display );
        fe->release< gfx::msl_object_t >( _density );
        fe->release< gfx::streamout_object_t >( &_samples );
        fe->release< gfx::geometry_object_t >( &_points );
        fe->release< gfx::state_object_t >( &_state );
    }

    void_t on_shutdown() noexcept override
    {
        motor::release( motor::move( _display ) );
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
        motor::shared( density_field( d3d, smoke, &passed ) ) );
    int const result = carrier->exec();
    motor::release( motor::move( carrier ) );
    motor::concurrent::global::deinit();
    motor::io::global::deinit();
    motor::profiling::global::deinit();
    motor::log::global::deinit();
    auto const remaining = motor::memory::global::dump_to_std();
    return result != 0 ? result : ( remaining != 0 || ( smoke && !passed ) ? 1 : 0 );
}
