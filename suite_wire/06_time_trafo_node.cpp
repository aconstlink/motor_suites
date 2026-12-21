// SPDX-FileCopyrightText: 2026 Alex Link
// SPDX-License-Identifier: MIT

#include <motor/platform/global.h>
#include <motor/wire/kit/time_trafo_node.hpp>

#include <algorithm>
#include <array>
#include <cmath>

using namespace motor::core::types;

namespace
{
class test_app : public motor::application::app
{
    using node_t = motor::wire::time_trafo_node_t;
    static constexpr int_t samples_per_second = 100;
    static constexpr int_t seconds = 12;
    static constexpr int_t count = seconds * samples_per_second + 1;

    node_t _node;
    float_t _start = 2.0f;
    float_t _duration = 3.0f;
    bool_t _looped = false;
    bool_t _playing = true;
    float_t _time = 0.0f;

    std::array< float_t, count > _input{}, _local{}, _normalized{}, _active{};
    double_t _xmin = 0.0, _xmax = seconds;

    void_t sample( float_t const time ) noexcept
    {
        _node.borrow_time_is()->set_value( time );
        _node.execute();
    }

    void_t rebuild() noexcept
    {
        _node.set_time_mode( _looped ? node_t::time_mode::looped : node_t::time_mode::continuous );
        _node.borrow_start_is()->set_value( _start );
        _node.borrow_duration_is()->set_value( _duration );

        // Sample the node itself. The cursor is evaluated separately, at its exact time.
        for( int_t i = 0; i < count; ++i )
        {
            _input[ i ] = float_t( i ) / samples_per_second;
            sample( _input[ i ] );
            _local[ i ] = _node.borrow_time_local_os()->get_value();
            _normalized[ i ] = _node.borrow_time_normalized_os()->get_value();
            _active[ i ] = _node.borrow_active_os()->get_value() ? 1.0f : 0.0f;
        }
    }

    void_t on_init() noexcept override
    {
        motor::application::window_info_t wi;
        wi.window_name = "Wire | Time trafo node";
        wi.x = 100;
        wi.y = 100;
        wi.w = 960;
        wi.h = 680;
        wi.gen = motor::application::graphics_generation::gen4_gl4;
        send_window_message( create_window( wi ), []( window_view & wnd )
        {
            wnd.send_message( motor::application::show_message( { true } ) );
            wnd.send_message( motor::application::vsync_message_t( { true } ) );
        } );
        rebuild();
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t sv ) noexcept override
    {
        if( sv.close_changed ) close();
    }

    void_t on_update( update_data_in_t ud ) noexcept override
    {
        if( _playing ) _time = std::fmod( _time + ud.sec_dt, float_t( seconds ) );
    }

    void_t draw_plots() noexcept
    {
        sample( _time );
        ImGui::Text( "time: %.3f s     time_local: %.3f s     time_normalized: %.3f     active: %s",
            _time, _node.borrow_time_local_os()->get_value(),
            _node.borrow_time_normalized_os()->get_value(),
            _node.borrow_active_os()->get_value() ? "true" : "false" );

        float_t const h = std::max( 160.0f,
            ( ImGui::GetContentRegionAvail().y - ImGui::GetStyle().ItemSpacing.y ) * 0.5f );
        if( ImPlot::BeginPlot( "##seconds", { -1, h } ) )
        {
            ImPlot::SetupAxes( nullptr, "Time (s)" );
            ImPlot::SetupAxisLinks( ImAxis_X1, &_xmin, &_xmax );
            ImPlot::SetupAxisLimits( ImAxis_Y1, -6.5, seconds + 0.5, ImPlotCond_Once );
            ImPlot::SetupLegend( ImPlotLocation_NorthWest, ImPlotLegendFlags_Horizontal );
            ImPlot::PlotLine( "time", _input.data(), _input.data(), count );
            ImPlot::PlotLine( "time_local", _input.data(), _local.data(), count );
            ImPlot::PlotInfLines( "##cursor", &_time, 1 );
            ImPlot::EndPlot();
        }
        if( ImPlot::BeginPlot( "##signals", { -1, h } ) )
        {
            ImPlot::SetupAxes( "Input time (s)", "Value" );
            ImPlot::SetupAxisLinks( ImAxis_X1, &_xmin, &_xmax );
            ImPlot::SetupAxisLimits( ImAxis_Y1, -0.1, 1.25, ImPlotCond_Once );
            ImPlot::SetupLegend( ImPlotLocation_NorthWest, ImPlotLegendFlags_Horizontal );
            ImPlot::PlotStairs( "active", _input.data(), _active.data(), count,
                { ImPlotProp_Flags, ImPlotStairsFlags_Shaded, ImPlotProp_FillAlpha, 0.13f } );
            ImPlot::PlotLine( "time_normalized", _input.data(), _normalized.data(), count );
            ImPlot::PlotInfLines( "##cursor", &_time, 1 );
            ImPlot::EndPlot();
        }
    }

    bool_t on_tool( window_id_t const, tool_data_ref_t ) noexcept override
    {
        auto const * vp = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos( vp->WorkPos );
        ImGui::SetNextWindowSize( vp->WorkSize );
        ImGui::Begin( "Time trafo node", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings );

        ImGui::PushItemWidth( ImGui::GetContentRegionAvail().x * 0.29f );
        bool_t changed = ImGui::SliderFloat( "Start", &_start, 0.0f, 6.0f, "%.2f s" );
        ImGui::SameLine();
        changed |= ImGui::SliderFloat( "Duration", &_duration, -6.0f, 6.0f, "%.2f s" );
        ImGui::SameLine();
        changed |= ImGui::Checkbox( "Looped", &_looped );
        ImGui::PopItemWidth();

        if( ImGui::Button( _playing ? "Pause" : "Play", { 64, 0 } ) ) _playing = !_playing;
        ImGui::SameLine();
        if( ImGui::Button( "Reset" ) ) _time = 0.0f;
        ImGui::SameLine();
        if( ImGui::Button( "Go to start" ) )
        {
            _playing = false;
            _time = _start;
        }
        ImGui::SameLine();
        if( ImGui::Button( "Go to end" ) )
        {
            _playing = false;
            _time = _start + std::abs( _duration );
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth( -1.0f );
        if( ImGui::SliderFloat( "##time", &_time, 0.0f, float_t( seconds ), "%.3f s" ) )
            _playing = false;

        // Looped mode uses fmod, which is undefined for a zero divisor.
        if( _looped && _duration == 0.0f )
            ImGui::TextUnformatted( "Looped mode requires a non-zero duration." );
        else
        {
            if( changed ) rebuild();
            draw_plots();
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
