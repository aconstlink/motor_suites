

#include <motor/platform/global.h>
#include <motor/application/window/window_message_listener.h>

#include <motor/log/global.h>
#include <motor/memory/global.h>

#include <future>


int main( int argc, char ** argv )
{
    using namespace motor::core::types ;

    motor::application::carrier_mtr_t carrier = motor::platform::global_t::create_carrier() ;

    auto fut_update_loop = std::async( std::launch::async, [&]( void_t )
    {
        motor::application::window_message_listener_mtr_t msgl_in = motor::shared(
            motor::application::window_message_listener(), "[in] : message listener" ) ;

        motor::application::window_message_listener_mtr_t msgl_out = motor::shared(
            motor::application::window_message_listener(), "[out] : message listener" ) ;

        {
            motor::application::window_info_t wi ;
            wi.x = 100 ;
            wi.y = 100 ;
            wi.w = 800 ;
            wi.h = 600 ;

            auto wnd = carrier->create_window( wi ) ;
            wnd->register_in( motor::share( msgl_in ) ) ;
            wnd->register_out( motor::share( msgl_out ) ) ;

            wnd->send_message( motor::application::show_message( { true } ) ) ;
        
            {
                while( true ) 
                {
                    std::this_thread::sleep_for( std::chrono::milliseconds( 100 ) ) ;
                
                    motor::application::window_message_listener_t::state_vector_t sv ;
                    if( msgl_out->swap_and_reset( sv ) )
                    {
                        if( sv.close_changed )
                        {
                            break ;
                        }
                    }
                }
            }
            motor::release( motor::move( wnd ) ) ;
        }

        // open second window if first one has been closed
        {
            motor::application::window_info_t wi ;
            wi.x = 100 ;
            wi.y = 400 ;
            wi.w = 800 ;
            wi.h = 600 ;

            auto wnd = carrier->create_window( wi ) ;
            wnd->register_in( motor::share( msgl_in ) ) ;
            wnd->register_out( motor::share( msgl_out ) ) ;

            wnd->send_message( motor::application::show_message( { true } ) ) ;
            std::this_thread::sleep_for( std::chrono::milliseconds(500) ) ;
            wnd->send_message( motor::application::show_message( { false } ) ) ;
            std::this_thread::sleep_for( std::chrono::milliseconds(500) ) ;
            wnd->send_message( motor::application::show_message( { true } ) ) ;

            {
                while( true ) 
                {
                    std::this_thread::sleep_for( std::chrono::milliseconds( 100 ) ) ;
                
                    motor::application::window_message_listener_t::state_vector_t sv ;
                    if( msgl_out->swap_and_reset( sv ) )
                    {
                        if( sv.close_changed )
                        {
                            break ;
                        }
                    }
                }
            }

            motor::release( motor::move( wnd ) ) ;
        }

        motor::release( motor::move( msgl_in ) ) ;
        motor::release( motor::move( msgl_out ) ) ;
    }) ;

    auto fut_update_loop2 = std::async( std::launch::async, [&]( void_t )
    {
        motor::application::window_message_listener_mtr_t msgl_in = motor::shared(
            motor::application::window_message_listener(), "message listener" ) ;

        motor::application::window_message_listener_mtr_t msgl_out = motor::shared(
            motor::application::window_message_listener(), "message listener" ) ;

        motor::application::window_info_t wi ;
        wi.x = 200 ;
        wi.y = 100 ;
        wi.w = 800 ;
        wi.h = 600 ;

        auto wnd = carrier->create_window( wi ) ;
        wnd->register_in( motor::share( msgl_in ) ) ;
        wnd->register_out( motor::share( msgl_out ) ) ;

        wnd->send_message( motor::application::show_message( { true } ) ) ;
        
        {
            while( true ) 
            {
                std::this_thread::sleep_for( std::chrono::milliseconds( 100 ) ) ;
                
                motor::application::window_message_listener_t::state_vector_t sv ;
                if( msgl_out->swap_and_reset( sv ) )
                {
                    if( sv.close_changed )
                    {
                        break ;
                    }
                }
            }
        }

        motor::release( motor::move( wnd ) ) ;
        motor::release( motor::move( msgl_in ) ) ;
        motor::release( motor::move( msgl_out ) ) ;
    }) ;

    auto fut_update_loop3 = std::async( std::launch::async, [&]( void_t )
    {
        motor::application::window_message_listener_mtr_t msgl_in = motor::shared(
            motor::application::window_message_listener(), "message listener" ) ;

        motor::application::window_message_listener_mtr_t msgl_out = motor::shared(
            motor::application::window_message_listener(), "message listener" ) ;

        motor::application::window_info_t wi ;
        wi.x = 300 ;
        wi.y = 100 ;
        wi.w = 800 ;
        wi.h = 600 ;

        auto wnd = carrier->create_window( wi ) ;
        wnd->register_in( motor::share( msgl_in ) ) ;
        wnd->register_out( motor::share( msgl_out ) ) ;

        wnd->send_message( motor::application::show_message( { true } ) ) ;
        
        {
            while( true ) 
            {
                std::this_thread::sleep_for( std::chrono::milliseconds( 100 ) ) ;
                
                motor::application::window_message_listener_t::state_vector_t sv ;
                if( msgl_out->swap_and_reset( sv ) )
                {
                    if( sv.close_changed )
                    {
                        break ;
                    }
                }
            }
        }

        motor::release( motor::move( wnd ) ) ;
        motor::release( motor::move( msgl_in ) ) ;
        motor::release( motor::move( msgl_out ) ) ;
    }) ;

    auto fut_update_loop4 = std::async( std::launch::async, [&]( void_t )
    {
        motor::application::window_message_listener_mtr_t msgl_in = motor::shared(
            motor::application::window_message_listener(), "message listener" ) ;

        motor::application::window_message_listener_mtr_t msgl_out = motor::shared(
            motor::application::window_message_listener(), "message listener" ) ;

        motor::application::window_info_t wi ;
        wi.x = 400 ;
        wi.y = 100 ;
        wi.w = 800 ;
        wi.h = 600 ;

        auto wnd = carrier->create_window( wi ) ;
        wnd->register_in( motor::share( msgl_in ) ) ;
        wnd->register_out( motor::share( msgl_out ) ) ;

        wnd->send_message( motor::application::show_message( { true } ) ) ;
        
        {
            while( true ) 
            {
                std::this_thread::sleep_for( std::chrono::milliseconds( 100 ) ) ;
                
                motor::application::window_message_listener_t::state_vector_t sv ;
                if( msgl_out->swap_and_reset( sv ) )
                {
                    if( sv.close_changed )
                    {
                        break ;
                    }
                }
            }
        }

        motor::release( motor::move( wnd ) ) ;
        motor::release( motor::move( msgl_in ) ) ;
        motor::release( motor::move( msgl_out ) ) ;
    }) ;
    
    // end the program by closing the carrier
    auto fut_end = std::async( std::launch::async, [&]( void_t )
    {
        fut_update_loop.wait() ;
        fut_update_loop2.wait() ;
        fut_update_loop3.wait() ;
        fut_update_loop4.wait() ;

        carrier->close() ;
    } ) ;

    auto const ret = carrier->exec() ;
    
    motor::release( motor::move( carrier ) ) ;

    motor::log::global::deinit() ;
    motor::memory::global::dump_to_std() ;


    return ret ;
}