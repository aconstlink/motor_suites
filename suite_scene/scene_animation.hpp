// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include <motor/concurrent/global.h>
#include <motor/concurrent/sync_object.hpp>
#include <motor/wire/kit/time_node.hpp>
#include <thread>

namespace scene_animation
{
// The final Wire node signals ready after the animation tracks have been combined.
inline motor::core::types::void_t evaluate_pose( motor::wire::time_node_mtr_t const start,
    motor::wire::funk_node_mtr_t const end, motor::concurrent::sync_object_ref_t ready )
{
    ready.reset();
    motor::concurrent::global_t::schedule(
        start->get_task(), motor::concurrent::schedule_type::pool );
    ready.wait();

    // Let the final task restore its input count before the next update or shutdown.
    auto task = end->get_task();
    while( task->is_executing() )
    {
        std::this_thread::yield();
    }
    motor::release( motor::move( task ) );
}
} // namespace scene_animation
