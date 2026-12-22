// SPDX-FileCopyrightText: 2026 Alex Link
// SPDX-License-Identifier: MIT

#include <motor/platform/global.h>

using namespace motor::core::types;

namespace
{
class test_app : public motor::application::app
{
    void_t on_init() noexcept override
    {
        motor::application::window_info_t wi;
        wi.window_name = "Animation";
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
    }

    void_t on_event( window_id_t const,
        motor::application::window_message_listener::state_vector_cref_t sv ) noexcept override
    {
        if( sv.close_changed ) close();
    }

    void_t on_update( update_data_in_t ud ) noexcept override
    {
    }

    void_t on_render( window_id_t const wid, motor::graphics::gen4::frontend_ptr_t fe,
        render_data_in_t rd ) noexcept override
    {
    }

    bool_t on_tool( window_id_t const wid, tool_data_ref_t td ) noexcept override
    {
        return true;
    }

    void_t on_shutdown() noexcept override
    {
    }
};
} // namespace

int main()
{
    return motor::platform::global_t::create_and_exec< test_app >();
}
