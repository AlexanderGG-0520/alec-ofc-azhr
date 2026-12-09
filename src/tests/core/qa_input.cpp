// Copyright 2026 Azahar YW contributors
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

#include <catch2/catch_test_macros.hpp>
#include "core/qa_input.h"

TEST_CASE("QA HID input is bounded and releases to neutral", "[core][qa][input]") {
    Core::QAInput input;
    REQUIRE_FALSE(input.Pending());
    REQUIRE_FALSE(input.Consume().has_value());
    REQUIRE(input.Set({1, 0, 154, 319, 239, true}, 2));
    REQUIRE_FALSE(input.Set({}, 1));
    for (int i = 0; i < 2; ++i) {
        const auto sample = input.Consume();
        REQUIRE(sample.has_value());
        REQUIRE(sample->buttons == 1);
        REQUIRE(sample->circle_y == 154);
        REQUIRE(sample->touch_x == 319);
        REQUIRE(sample->touch_y == 239);
        REQUIRE(sample->touch);
    }
    REQUIRE(input.Pending());
    const auto neutral = input.Consume();
    REQUIRE(neutral.has_value());
    REQUIRE(neutral->buttons == 0);
    REQUIRE(neutral->circle_y == 0);
    REQUIRE_FALSE(neutral->touch);
    REQUIRE_FALSE(input.Pending());
    REQUIRE_FALSE(input.Consume().has_value());
}

TEST_CASE("QA HID rejects invalid samples and supports early release", "[core][qa][input]") {
    Core::QAInput input;
    REQUIRE_FALSE(input.Set({}, 0));
    REQUIRE_FALSE(input.Set({}, Core::QAInput::MaxPolls + 1));
    REQUIRE_FALSE(input.Set({0x1000}, 1));
    REQUIRE_FALSE(input.Set({0, 154, 154}, 1));
    REQUIRE_FALSE(input.Set({0, -155, 0}, 1));
    REQUIRE_FALSE(input.Set({0, 0, 0, 320, 0, true}, 1));
    REQUIRE_FALSE(input.Set({0, 0, 0, 0, 240, true}, 1));
    REQUIRE(input.Set({1}, 20));
    input.Release();
    REQUIRE(input.Consume()->buttons == 0);
    REQUIRE_FALSE(input.Pending());
    REQUIRE(input.Set({2}, 20));
    input.Clear();
    REQUIRE_FALSE(input.Consume().has_value());
}
