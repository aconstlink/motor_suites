// SPDX-FileCopyrightText: 2026 Alex Link
// SPDX-License-Identifier: MIT

#include <motor/core/timed_state_machine.hpp>
#include <motor/platform/global.h>
#include <motor/tool/imgui/graph_viewer.h>
#include <motor/tool/imgui/player_controller.h>
#include <motor/tool/imgui/timeline.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <deque>

using namespace motor::core::types;

namespace
{
enum class phase
{
    hidden,
    appearing,
    visible,
    disappearing,
    abort
};
enum class result
{
    ok,
    stay,
    failed
};

using machine_t = motor::core::timed_state_machine< phase, result >;
using event_t = machine_t::call_state;
using transport_t = motor::tool::player_controller_t::player_state;

constexpr struct
{
    phase id;
    char const * name;
    size_t duration;
    float_t x, y;
} phases[] = { { phase::hidden, "Hidden", 1000, -350, 0 },
    { phase::appearing, "Appearing", 1000, -115, 92 }, { phase::visible, "Visible", 5000, 130, 28 },
    { phase::disappearing, "Disappearing", 1000, -110, -56 },
    { phase::abort, "Abort", 0, 150, -160 } };

constexpr struct
{
    phase from, to;
    result when;
} transitions[] = //
    {
        //
        { phase::hidden, phase::appearing, result::ok },
        { phase::appearing, phase::visible, result::ok },
        { phase::visible, phase::disappearing, result::ok },
        { phase::disappearing, phase::hidden, result::ok },
        { phase::abort, phase::hidden, result::ok },

        { phase::hidden, phase::hidden, result::stay },
        { phase::appearing, phase::appearing, result::stay },
        { phase::visible, phase::visible, result::stay },
        { phase::disappearing, phase::disappearing, result::stay },
        { phase::abort, phase::abort, result::stay },

        { phase::hidden, phase::abort, result::failed },
        { phase::appearing, phase::abort, result::failed },
        { phase::visible, phase::abort, result::failed },
        { phase::disappearing, phase::abort, result::failed }
        //
};

machine_t make_machine()
{
    machine_t m;
    for( auto const & p : phases ) m.add_state( p.id, p.duration );
    for( auto const & t : transitions ) m.add_transition( t.from, t.to, t.when );
    return m;
}

char const * name( event_t e )
{
    switch( e )
    {
    case event_t::enter:
        return "enter";
    case event_t::leave:
        return "leave";
    case event_t::abort:
        return "abort";
    }
    return "?";
}

class test_app : public motor::application::app
{
    using clock = std::chrono::steady_clock;

    static constexpr size_t end_ms = 16000;

    motor::tool::timeline_t _timeline{ "Scene time" };
    motor::tool::player_controller_t _player;
    motor::tool::imgui::canvas_2d_t _canvas;
    motor::tool::imgui::graph_viewer_t _graph;
    std::array< size_t, std::size( phases ) > _node_ids{};
    bool_t _fit_graph = true;
    bool_t _show_failed = true;

    machine_t _machine = make_machine();
    double_t _playhead_ms = 0;

    clock::time_point _previous = clock::now();

    struct entry
    {
        size_t first, last, count;
        phase state;
        event_t type;
    };
    std::deque< entry > _log;

    void_t sample( size_t ms )
    {
        _machine.update( ms, [ & ]( machine_t::state_funk_params const & p )
        {
            if( !_log.empty() && ms >= _log.back().last && _log.back().type == p.call_type &&
                _log.back().state == p.cur_state && p.call_type == event_t::abort )
            {
                _log.back().last = ms;
                ++_log.back().count;
            }
            else
            {
                if( _log.size() == 12 ) _log.pop_front();
                _log.push_back( { ms, ms, 1, p.cur_state, p.call_type } );
            }

            switch( p.call_type )
            {
            case event_t::leave:
                return result::ok;
            case event_t::abort:
                return result::failed;
            case event_t::enter:
                break; // Notification only; the machine ignores the result.
            }
            return result::stay;
        } );
    }

    void_t restart()
    {
        _machine = make_machine();
        _playhead_ms = 0;
        _log.clear();
        sample( 0 );
    }

    void_t init_graph()
    {
        for( auto const & p : phases )
        {
            char_t title[ 64 ];
            std::snprintf( title, sizeof( title ), "%s  %zu ms", p.name, p.duration );
            motor::tool::imgui::graph_viewer_t::node_info n;
            n.title = title;
            n.pos = motor::math::vec2f_t{ p.x, p.y };
            n.size = motor::math::vec2f_t{ 195.0f, 40.0f };
            n.header_color = p.id == phase::abort ? ImColor( 136, 61, 63 ) : ImColor( 51, 88, 103 );
            n.body_color = ImColor( 40, 47, 50 );
            n.border_color = ImColor( 108, 125, 131 );
            _node_ids[ size_t( p.id ) ] = _graph.add_node( n );
        }
    }

    void_t draw_graph()
    {
        ImColor const ok( 83, 220, 171 ), failed( 255, 121, 108 );
        ImGui::TextUnformatted( "Outgoing:" );
        ImGui::SameLine();
        ImGui::TextColored( ok.Value, "ok" );
        ImGui::SameLine();
        ImGui::TextColored( failed.Value, "failed" );
        ImGui::SameLine();
        ImGui::Checkbox( "Show failed paths", &_show_failed );
        ImGui::SameLine();
        if( ImGui::SmallButton( "Fit graph" ) ) _fit_graph = true;

        float_t const h = std::max( 140.0f, ImGui::GetContentRegionAvail().y * 0.58f );
        if( ImGui::BeginChild( "State graph", { 0, h }, false,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse ) )
        {
            motor::tool::imgui::canvas_2d_t::draw_options opts;
            opts.draw_grid_coords = false;
            opts.grid_color = ImColor( 58, 63, 66 );
            if( _canvas.begin( "States", { 0, 0 }, opts ) )
            {
                if( _fit_graph )
                {
                    auto const [ lo, hi ] = _graph.calculate_extend();
                    _canvas.focus_via_rect( lo, hi );
                    _fit_graph = false;
                }
                _graph.begin( &_canvas );
                // Draw the reported state's routes last so they stay visible at crossings.
                for( bool_t highlight : { false, true } )
                {
                    for( auto const & t : transitions )
                    {
                        bool_t const from_reported = !_log.empty() && t.from == _log.back().state;
                        if( from_reported != highlight ||
                            ( !_show_failed && t.when == result::failed ) )
                            continue;
                        auto const color = t.when == result::ok
                                               ? ( highlight ? ok : ImColor( 88, 129, 117 ) )
                                               : ( highlight ? failed : ImColor( 132, 91, 88 ) );
                        _graph.draw_link(
                            { _node_ids[ size_t( t.from ) ], _node_ids[ size_t( t.to ) ], color } );
                    }
                }
                _graph.draw_all_nodes();
                _graph.end();
                _canvas.end();
            }
        }
        ImGui::EndChild();
    }

    void_t on_init() noexcept override
    {
        motor::application::window_info_t wi;
        wi.window_name = "Timed state machine";
        wi.x = 100;
        wi.y = 100;
        wi.w = 960;
        wi.h = 720;
        init_graph();
        send_window_message( create_window( wi ), []( window_view & wnd )
        {
            wnd.send_message( motor::application::show_message( { true } ) );
            wnd.send_message( motor::application::vsync_message_t( { true } ) );
        } );
        sample( 0 );
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t sv ) noexcept override
    {
        if( sv.close_changed ) close();
    }

    bool_t on_tool( window_id_t const, tool_data_ref_t ) noexcept override
    {
        auto const now = clock::now();
        auto const dt = std::chrono::duration< double, std::milli >( now - _previous ).count();
        _previous = now;

        auto const * vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos( vp->WorkPos );
        ImGui::SetNextWindowSize( vp->WorkSize );
        ImGui::Begin( "Timed state machine", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings );
        size_t const before = size_t( _playhead_ms );
        if( _player.get_state() == transport_t::play )
            _playhead_ms = std::min( double( end_ms ), _playhead_ms + dt );

        size_t const proposed = size_t( _playhead_ms );
        motor::tool::time_info_t time{ end_ms, proposed };
        if( _timeline.begin( time ) ) _timeline.end();
        auto const command = _player.do_tool( "Player" );

        size_t const selected = std::min( end_ms, time.cur_milli );
        if( command == transport_t::stop || ( command == transport_t::play && selected == end_ms ) )
            restart();
        else
        {
            if( selected != proposed ) _playhead_ms = double( selected );
            if( selected != before ) sample( selected );
            if( selected == end_ms ) _player.set_pause();
        }
        size_t const ms = size_t( _playhead_ms );

        ImGui::Text( "Scene time: %zu ms   |   Last reported state:", ms );
        for( auto const & p : phases )
        {
            if( p.id != phase::hidden ) ImGui::SameLine();
            if( !_log.empty() && _log.back().state == p.id )
                ImGui::TextColored( ImVec4( 0.35f, 0.90f, 0.74f, 1.0f ), "%s", p.name );
            else
                ImGui::TextDisabled( "%s", p.name );
        }
        ImGui::Separator();
        draw_graph();
        ImGui::TextUnformatted( "Callback history (newest first)" );
        for( auto i = _log.rbegin(); i != _log.rend(); ++i )
        {
            auto const * state_name = phases[ size_t( i->state ) ].name;
            if( i->count == 1 )
                ImGui::Text( "%5zu ms  %-10s  %s", i->first, name( i->type ), state_name );
            else
                ImGui::Text( "%5zu .. %5zu ms  %-10s  %s  (x%zu)", i->first, i->last,
                    name( i->type ), state_name, i->count );
        }
        ImGui::End();
        return true;
    }
};
} // namespace

int main()
{
    return motor::platform::global_t::create_and_exec< test_app >();
}
