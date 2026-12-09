// Copyright 2026 Azahar YW contributors
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

#include <chrono>
#include <thread>
#include <catch2/catch_test_macros.hpp>
#include "core/frame_advance_control.h"
#include "core/qa_state_request.h"

TEST_CASE("QA frame advance confirms only paused frame boundaries", "[core][qa][frame]") {
    using namespace std::chrono_literals;
    Core::FrameAdvanceControl gate;
    gate.Advance(); // No stale permit while running.
    gate.SetEnabled(true);
    bool first_wait = false;
    bool second_wait = false;
    // Explicit join below keeps this test compatible with Android NDK libc++.
    std::thread worker([&] {
        first_wait = gate.Wait(true);
        second_wait = gate.Wait(true);
    });
    const auto await_boundary = [&](u64 boundary) {
        const auto deadline = std::chrono::steady_clock::now() + 2s;
        do {
            const auto sample = gate.GetSnapshot();
            if (sample.waiting_at_frame && sample.boundary == boundary) {
                return true;
            }
            std::this_thread::sleep_for(1ms);
        } while (std::chrono::steady_clock::now() < deadline);
        return false;
    };
    const bool first = await_boundary(1);
    const bool stale = gate.TryAdvanceAtFrame(0);
    const bool advanced = gate.TryAdvanceAtFrame(1);
    const bool duplicate = gate.TryAdvanceAtFrame(1);
    const bool second = await_boundary(2);
    gate.SetEnabled(false);
    worker.join();
    REQUIRE(first);
    REQUIRE_FALSE(stale);
    REQUIRE(advanced);
    REQUIRE_FALSE(duplicate);
    REQUIRE(second);
    REQUIRE(first_wait);
    REQUIRE(second_wait);
    REQUIRE_FALSE(gate.GetSnapshot().waiting_at_frame);
}

TEST_CASE("QA auxiliary waits do not increment frame boundaries", "[core][qa][frame]") {
    Core::FrameAdvanceControl gate;
    gate.SetEnabled(true);
    gate.Advance();
    REQUIRE(gate.Wait(false));
    REQUIRE(gate.GetSnapshot().boundary == 0);
    gate.SetEnabled(false);
    REQUIRE_FALSE(gate.Wait(true));
}

TEST_CASE("QA savestate completion is correlated and cancellable", "[core][qa][state]") {
    using Request = Core::QAStateRequest;
    Request request;
    REQUIRE_FALSE(request.Pending());
    const auto first = request.Queue(false, 1);
    REQUIRE(first.has_value());
    REQUIRE(request.Pending());
    REQUIRE_FALSE(request.Queue(true, 2).has_value());
    request.Finish(*first + 1, true);
    REQUIRE(request.Pending());
    request.Finish(*first, true);
    REQUIRE(request.Get().phase == Request::Phase::Completed);
    const auto second = request.Queue(true, 1);
    REQUIRE(second.has_value());
    REQUIRE(*second != *first);
    request.Finish(*first, false, "stale");
    REQUIRE(request.Pending());
    request.Cancel();
    REQUIRE_FALSE(request.Pending());
    REQUIRE(request.Get().phase == Request::Phase::Failed);
    REQUIRE_FALSE(request.Get().error.empty());
}
