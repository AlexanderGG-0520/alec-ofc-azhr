// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

#include <catch2/catch_test_macros.hpp>
#include "common/settings.h"

TEST_CASE("MSAA configuration maps to supported sample count requests", "[video_core][msaa]") {
    using Settings::AntiAliasingMethod;
    using Settings::GetAntiAliasingSampleCount;
    REQUIRE(GetAntiAliasingSampleCount(AntiAliasingMethod::None) == 1);
    REQUIRE(GetAntiAliasingSampleCount(AntiAliasingMethod::MSAAx2) == 2);
    REQUIRE(GetAntiAliasingSampleCount(AntiAliasingMethod::MSAAx4) == 4);
    REQUIRE(GetAntiAliasingSampleCount(AntiAliasingMethod::MSAAx8) == 8);
    REQUIRE(GetAntiAliasingSampleCount(AntiAliasingMethod::MSAAx16) == 16);
    REQUIRE(GetAntiAliasingSampleCount(static_cast<AntiAliasingMethod>(99)) == 1);
}
