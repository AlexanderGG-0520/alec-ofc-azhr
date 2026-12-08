// Copyright 2026 Azahar YW contributors
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.
#pragma once

#include <atomic>
#include <chrono>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include "common/common_types.h"

namespace Core {

// One host-only request at a time. Never serialized with the guest state.
class QAStateRequest {
public:
    enum class Phase { Idle, Pending, Completed, Failed };
    struct Snapshot {
        u64 id{};
        bool load{};
        u32 slot{};
        Phase phase{Phase::Idle};
        std::string error;
        std::chrono::steady_clock::time_point queued_at{};
    };

    std::optional<u64> Queue(bool load, u32 slot) {
        std::scoped_lock lock{mutex};
        if (pending.load(std::memory_order_relaxed)) {
            return std::nullopt;
        }
        state = {++sequence, load, slot, Phase::Pending, {}, std::chrono::steady_clock::now()};
        pending.store(true, std::memory_order_release);
        return state.id;
    }

    bool Pending() const {
        return pending.load(std::memory_order_acquire);
    }

    Snapshot Get() const {
        std::scoped_lock lock{mutex};
        return state;
    }

    void Finish(u64 id, bool ok, std::string error = {}) {
        std::scoped_lock lock{mutex};
        if (state.id != id || state.phase != Phase::Pending) {
            return;
        }
        state.phase = ok ? Phase::Completed : Phase::Failed;
        state.error = std::move(error);
        pending.store(false, std::memory_order_release);
    }

    void Cancel() {
        std::scoped_lock lock{mutex};
        if (state.phase == Phase::Pending) {
            state.phase = Phase::Failed;
            state.error = "emulation stopped before state operation completed";
            pending.store(false, std::memory_order_release);
        }
    }

private:
    mutable std::mutex mutex;
    std::atomic_bool pending{false};
    u64 sequence{};
    Snapshot state;
};

} // namespace Core
