// Copyright 2026 Azahar YW contributors
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.
#pragma once

#include <atomic>
#include <mutex>
#include <optional>
#include "common/common_types.h"

namespace Core {

// Host-only, per-system input override. Not part of the guest save state.
class QAInput {
public:
    struct Sample {
        u32 buttons{};
        s16 circle_x{};
        s16 circle_y{};
        u16 touch_x{};
        u16 touch_y{};
        bool touch{};
    };
    static constexpr u32 MaxPolls = 234 * 30;

    bool Set(Sample sample, u32 polls) {
        if (polls == 0 || polls > MaxPolls || (sample.buttons & ~0xFFFu) ||
            sample.circle_x < -154 || sample.circle_x > 154 ||
            sample.circle_y < -154 || sample.circle_y > 154 ||
            int(sample.circle_x) * sample.circle_x + int(sample.circle_y) * sample.circle_y >
                154 * 154 ||
            sample.touch_x >= 320 || sample.touch_y >= 240) {
            return false;
        }
        std::scoped_lock lock{mutex};
        // Do not silently replace an input sequence that has not finished.
        if (pending.load(std::memory_order_relaxed)) {
            return false;
        }
        current = sample;
        remaining = polls;
        pending.store(true, std::memory_order_release);
        return true;
    }

    // Called once per guest HID pad/touch update, not per host frame.
    std::optional<Sample> Consume() {
        if (!pending.load(std::memory_order_acquire)) {
            return std::nullopt;
        }
        std::scoped_lock lock{mutex};
        if (!pending.load(std::memory_order_relaxed)) {
            return std::nullopt;
        }
        if (remaining != 0) {
            --remaining;
            return current;
        }
        // Publish one neutral sample before returning to physical input.
        pending.store(false, std::memory_order_release);
        return Sample{};
    }

    void Release() {
        std::scoped_lock lock{mutex};
        current = {};
        remaining = 0;
        pending.store(true, std::memory_order_release);
    }

    void Clear() {
        std::scoped_lock lock{mutex};
        current = {};
        remaining = 0;
        pending.store(false, std::memory_order_release);
    }

    bool Pending() const {
        return pending.load(std::memory_order_acquire);
    }

private:
    std::atomic_bool pending{false};
    std::mutex mutex;
    Sample current{};
    u32 remaining{};
};

} // namespace Core
