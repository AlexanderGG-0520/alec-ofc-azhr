// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

#include <catch2/catch_test_macros.hpp>
#include "common/android_game_config.h"

using namespace AndroidGameConfig;

TEST_CASE("Android custom config paths use canonical title IDs", "[common][android_config]") {
    REQUIRE(RelativePath(0).empty());
    REQUIRE(RelativePath(0x000400000012F900ULL) == "custom/000400000012F900.ini");
}

TEST_CASE("Android custom config values reject malformed overrides", "[common][android_config]") {
    REQUIRE(Parse<int>("100", 5, 400) == 100);
    REQUIRE_FALSE(Parse<int>("100oops", 5, 400));
    REQUIRE_FALSE(Parse<int>("99999999999999999", 5, 400));
    REQUIRE_FALSE(Parse<int>("401", 5, 400));
    REQUIRE_FALSE(Parse<unsigned>("-1", 0, 18));
    REQUIRE(Parse<float>("0.75", 0.f, 1.f) == 0.75f);
    REQUIRE_FALSE(Parse<float>("NaN", 0.f, 1.f));
    REQUIRE_FALSE(Parse<float>("inf", 0.f, 1.f));
    REQUIRE_FALSE(Parse<float>("0.5x", 0.f, 1.f));
    REQUIRE_FALSE(Parse<float>("1.1", 0.f, 1.f));
    REQUIRE(Parse<bool>("false", false, true) == false);
    REQUIRE(Parse<bool>("1", false, true) == true);
    REQUIRE_FALSE(Parse<bool>("maybe", false, true));
    enum class Filter : unsigned { None, Linear };
    REQUIRE(Parse<Filter>("1", Filter::None, Filter::Linear) == Filter::Linear);
    REQUIRE_FALSE(Parse<Filter>("2", Filter::None, Filter::Linear));
}

TEST_CASE("Android frame limiter inherits individual global keys", "[common][android_config]") {
    auto v = ResolveFrameLimit(true, 100, {}, {});
    REQUIRE_FALSE(v.custom);
    REQUIRE(v.value == 100);
    v = ResolveFrameLimit(false, 100, true, {});
    REQUIRE(v.custom);
    REQUIRE(v.value == 100);
    v = ResolveFrameLimit(true, 100, false, 150);
    REQUIRE(v.custom);
    REQUIRE(v.value == 0);
    v = ResolveFrameLimit(true, 100, {}, 150);
    REQUIRE(v.custom);
    REQUIRE(v.value == 150);
    v = ResolveFrameLimit(false, 100, {}, 150);
    REQUIRE(v.custom);
    REQUIRE(v.value == 0);
}
