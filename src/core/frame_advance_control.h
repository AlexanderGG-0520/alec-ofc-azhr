// Copyright 2026 Azahar YW contributors
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.
#pragma once

#include <atomic>
#include <condition_variable>
#include <mutex>
#include "common/common_types.h"

namespace Core {

// Host-side pause gate. Auxiliary waits (startup/savestates) are not frame boundaries.
class FrameAdvanceControl {
public:
    struct Snapshot {
        bool enabled{};
        bool waiting_at_frame{};
        u64 boundary{};
    };

    bool Enabled() const {
        return enabled.load(std::memory_order_acquire);
    }

    void SetEnabled(bool value) {
        std::scoped_lock lock{mutex};
        if (enabled.load(std::memory_order_relaxed) == value) {
            return;
        }
        permit = false;
        enabled.store(value, std::memory_order_release);
        if (!value) {
            ++resume_epoch;
            waiting_at_frame = false;
            condition.notify_all();
        }
    }

    void Advance() {
        std::scoped_lock lock{mutex};
        if (enabled.load(std::memory_order_relaxed)) {
            permit = true;
            condition.notify_one();
        }
    }

    bool TryAdvanceAtFrame(u64 expected) {
        std::scoped_lock lock{mutex};
        if (!enabled.load(std::memory_order_relaxed) || !waiting_at_frame || permit ||
            boundary != expected) {
            return false;
        }
        permit = true;
        condition.notify_one();
        return true;
    }

    Snapshot GetSnapshot() const {
        std::scoped_lock lock{mutex};
        return {enabled.load(std::memory_order_relaxed), waiting_at_frame && !permit,
                boundary};
    }

    // Returns true if pause mode handled this wait, even when resume woke it.
    bool Wait(bool frame_boundary) {
        if (!Enabled()) {
            return false;
        }
        std::unique_lock lock{mutex};
        if (!enabled.load(std::memory_order_relaxed)) {
            return false;
        }
        if (frame_boundary) {
            ++boundary;
        }
        waiting_at_frame = frame_boundary;
        const auto epoch = resume_epoch;
        condition.wait(lock, [this, epoch] {
            return resume_epoch != epoch || !enabled.load(std::memory_order_relaxed) || permit;
        });
        if (resume_epoch == epoch) {
            permit = false;
        }
        waiting_at_frame = false;
        return true;
    }

private:
    std::atomic_bool enabled{false};
    mutable std::mutex mutex;
    std::condition_variable condition;
    bool permit{};
    bool waiting_at_frame{};
    u64 boundary{};
    u64 resume_epoch{};
};

} // namespace Core
