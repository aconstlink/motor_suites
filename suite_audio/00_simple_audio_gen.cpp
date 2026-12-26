#include <motor/platform/global.h>
#include <motor/tool/imgui/player_controller.h>
#include <motor/log/global.h>
#include <motor/memory/global.h>
#include <motor/concurrent/global.h>

#include <cmath>
#include <utility>

namespace this_file
{
using namespace motor::core::types;

class my_app : public motor::application::app
{
    motor_this_typedefs( my_app );

    motor::tool::player_controller_t player;
    motor::audio::buffer_object_t buffer{ "gen.sine" };
    motor::audio::execution_options command = motor::audio::execution_options::stop;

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

        constexpr size_t sample_rate = 96000;
        constexpr size_t frames = 4 * sample_rate;
        constexpr double_t frequency = 100.0;
        constexpr double_t amplitude = 0.3;
        double_t const pi = motor::math::constants<double_t>::pi();
        motor::vector<float_t> samples( 2 * frames );
        for( size_t i = 0; i < frames; ++i )
        {
            double_t const t = double_t( i ) / sample_rate;
            float_t const sample = float_t( amplitude * std::sin( 2.0 * pi * frequency * t ) );
            samples[2 * i] = sample;
            samples[2 * i + 1] = sample;
        }
        buffer.set_samples( motor::audio::channels::stereo, sample_rate, std::move( samples ) );
    }

    void_t on_audio( motor::audio::frontend_ptr_t frontend, audio_data_in_t ad ) noexcept override
    {
        motor::audio::backend::execute_detail ed;
        if( ad.first_frame ) frontend->configure( &buffer );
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
        if( ImGui::Begin( "Sine playback" ) )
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
