#include <motor/platform/global.h>
#include <motor/tool/imgui/player_controller.h>
#include <motor/log/global.h>
#include <motor/memory/global.h>
#include <motor/concurrent/global.h>
#include <motor/concurrent/parallel_for.hpp>

#include <cmath>
#include <utility>

namespace this_file
{
using namespace motor::core::types;

class my_app : public motor::application::app
{
    motor_this_typedefs( my_app );

    motor::tool::player_controller_t player;
    motor::audio::buffer_object_t buffer{ "gen.waveform" };
    motor::audio::execution_options command = motor::audio::execution_options::stop;

    enum waveform { sine, square, sawtooth };
    int wave = sine;
    int frequency = 100;
    float_t amplitude = 0.3f;
    bool_t update_buffer = true;

    void_t generate_buffer()
    {
        constexpr size_t sample_rate = 44100;
        double_t const pi = motor::math::constants<double_t>::pi();
        motor::vector<float_t> samples( sample_rate );

        // One second of mono audio. Each worker owns a disjoint sample range.
        motor::concurrent::parallel_for<size_t>( motor::concurrent::range_1d<size_t>( 0, samples.size() ),
            [&]( motor::concurrent::range_1d<size_t> const & range )
        {
            for( size_t i = range.begin(); i < range.end(); ++i )
            {
                double_t const phase = 2.0 * pi * frequency * i / sample_rate;
                double_t value = 0.0;
                if( wave == sine )
                {
                    value = std::sin( phase );
                }
                else
                {
                    // Only include harmonics below the Nyquist frequency.
                    size_t const step = wave == square ? 2 : 1;
                    for( size_t n = 1; frequency * n < sample_rate / 2; n += step )
                    {
                        double_t const sign = n % 2 == 0 ? -1.0 : 1.0;
                        value += sign * std::sin( n * phase ) / n;
                    }
                    value *= ( wave == square ? 4.0 : 2.0 ) / pi;
                }
                samples[i] = float_t( amplitude * value );
            }
        } );
        buffer.set_samples( motor::audio::channels::mono, sample_rate, std::move( samples ) );
    }

    void_t on_init( void_t ) noexcept override
    {
        motor::application::window_info_t wi;
        wi.x = 100;
        wi.y = 100;
        wi.w = 800;
        wi.h = 600;
        wi.gen = motor::application::graphics_generation::gen4_auto;

        this_t::send_window_message( this_t::create_window( wi ),
            []( motor::application::app::window_view & wnd )
        {
            wnd.send_message( motor::application::show_message( { true } ) );
            wnd.send_message( motor::application::cursor_message_t( { true } ) );
            wnd.send_message( motor::application::vsync_message_t( { true } ) );
        } );
    }

    void_t on_audio( motor::audio::frontend_ptr_t frontend, audio_data_in_t ad ) noexcept override
    {
        motor::audio::backend::execute_detail ed;
        if( ad.first_frame || update_buffer )
        {
            generate_buffer();
            if( ad.first_frame )
            {
                frontend->configure( &buffer );
            }
            else
            {
                ed.to = motor::audio::execution_options::stop;
                frontend->execute( &buffer, ed );
                frontend->update( &buffer );
            }
            update_buffer = false;
        }
        ed.to = command;
        frontend->execute( &buffer, ed );
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t sv ) noexcept override
    {
        if( sv.close_changed ) this->close();
    }

    bool_t on_tool( window_id_t const, motor::application::app::tool_data_ref_t ) noexcept override
    {
        if( ImGui::Begin( "Waveform generator" ) )
        {
            using state = motor::tool::player_controller_t::player_state;
            using action = motor::audio::execution_options;
            switch( player.do_tool( "Player" ) )
            {
            case state::play: command = action::play; break;
            case state::pause: command = action::pause; break;
            case state::stop: command = action::stop; break;
            default: break;
            }

            static char const * const names[] = { "Sine", "Square", "Sawtooth" };
            update_buffer |= ImGui::SliderInt( "Frequency (Hz)", &frequency, 100, 1000, "%d", ImGuiSliderFlags_AlwaysClamp );
            update_buffer |= ImGui::SliderFloat( "Amplitude", &amplitude, 0.0f, 1.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp );
            update_buffer |= ImGui::ListBox( "Waveform", &wave, names, IM_ARRAYSIZE( names ) );
        }
        ImGui::End();

        return true;
    }
};
} // namespace this_file

int main( motor::core::types::void_t )
{
    using namespace motor::core::types;

    motor::application::carrier_mtr_t carrier =
        motor::platform::global_t::create_carrier( motor::shared( this_file::my_app() ) );

    auto const ret = carrier->exec();

    motor::release( motor::move( carrier ) );

    motor::concurrent::global::deinit();
    motor::log::global::deinit();
    motor::memory::global::dump_to_std();

    return ret;
}
