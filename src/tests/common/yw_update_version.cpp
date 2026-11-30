// Copyright 2026 Azahar Emulator Project
// Licensed under GPLv3 or any later version

#include <catch2/catch_test_macros.hpp>
#include "common/yw_update_version.h"

TEST_CASE("YW update version compares all three numeric components", "[common][update]") {
    using Common::YwUpdate::ParseYwVersion;
    const auto current = ParseYwVersion("yw-v0.5.1");
    REQUIRE(current);
    CHECK(ParseYwVersion("yw-v0.5.1") == current);
    CHECK(ParseYwVersion("yw-v0.5.0") < current);
    CHECK(ParseYwVersion("yw-v0.5.2") > current);
    CHECK(ParseYwVersion("yw-v0.10.0") > ParseYwVersion("yw-v0.9.99"));
    CHECK(ParseYwVersion("yw-v1.0.0") > ParseYwVersion("yw-v0.99.99"));
}

TEST_CASE("YW update rejects unknown or malformed versions", "[common][update]") {
    using Common::YwUpdate::ParseYwVersion;
    for (const auto tag : {"", "f345c44", "2127.0", "v0.5.1", "yw-vv0.5.1",
                           "yw-v0.5", "yw-v0.5.1.0", "yw-v0..1", "yw-v0.5.1-rc1",
                           "yw-v0.5.-1", "yw-v0.5.+1", "yw-v0.5. 1",
                           "yw-v42949672960.0.0"}) {
        CHECK_FALSE(ParseYwVersion(tag));
    }
}
