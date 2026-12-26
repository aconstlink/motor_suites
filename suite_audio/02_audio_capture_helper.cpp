#include <motor/platform/audio/audio_capture_helper.h>
#include <motor/memory/global.h>
#include <motor/log/global.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <thread>

int main()
{
    using namespace std::chrono;
    motor::platform::audio_capture_helper_mtr_t helper =
        motor::platform::audio_capture_helper_t::create();
    if( !helper || !helper->init( motor::audio::channels::mono, motor::audio::frequency::freq_48k ) )
    {
        std::fprintf( stderr, "Could not initialize system audio capture.\n" );
        if( helper ) motor::release( motor::move( helper ) );
        motor::log::global::deinit();
        return 1;
    }

    helper->start();
    {
        motor::vector<float> samples;
        auto const deadline = steady_clock::now() + seconds( 10 );
        while( steady_clock::now() < deadline )
        {
            samples.clear();
            if( !helper->capture( samples ) || samples.empty() )
            {
                std::this_thread::sleep_for( milliseconds( 1 ) );
                continue;
            }

            double sum = 0.0;
            for( double const sample : samples ) sum += sample * sample;
            std::printf( "[%zu] RMS %.6f\n", samples.size(), std::sqrt( sum / samples.size() ) );
        }
    }
    helper->stop();
    helper->release();
    motor::release( motor::move( helper ) );
    motor::log::global::deinit();
    motor::memory::global::dump_to_std();
    return 0;
}
