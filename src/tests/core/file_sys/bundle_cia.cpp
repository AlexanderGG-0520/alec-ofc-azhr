// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

#include <limits>
#include <catch2/catch_test_macros.hpp>
#include "common/file_util.h"
#include "core/file_sys/cia_container.h"
#include "core/loader/loader.h"

using namespace FileSys;

TEST_CASE("Bundle CIA layout is bounded before parsing", "[core][cia][tar]") {
    CIAHeader header{};
    header.header_size = CIA_HEADER_SIZE;
    header.tik_size = 0x200;
    header.tmd_size = 0x300;
    header.content_size = 0x400;
    const auto layout = ValidateBundleCIALayout(header, 0x2940);
    REQUIRE(layout);
    REQUIRE(layout->content_offset == 0x2540);
    REQUIRE(layout->content_end == 0x2940);
    REQUIRE_FALSE(ValidateBundleCIALayout(header, 0x293F));

    header.meta_size = CIA_METADATA_SIZE;
    REQUIRE_FALSE(ValidateBundleCIALayout(header, 0x2D3F));
    REQUIRE(ValidateBundleCIALayout(header, 0x2D40));
    header.meta_size = 1;
    REQUIRE_FALSE(ValidateBundleCIALayout(header, 0x3000));
    header.meta_size = 0;
    header.content_size = std::numeric_limits<u64>::max();
    REQUIRE_FALSE(ValidateBundleCIALayout(header, 0x3000));
    header.content_size = 0x400;
    header.tik_size = 0xFFFFFFFF;
    REQUIRE_FALSE(ValidateBundleCIALayout(header, 0x100000000ULL));
    header.tik_size = 0x200;
    header.header_size = 0;
    REQUIRE_FALSE(ValidateBundleCIALayout(header, 0x3000));
}

TEST_CASE("CIA content bitmap is bounded", "[core][cia][tar]") {
    CIAHeader header{};
    header.SetContentPresent(0);
    header.SetContentPresent(0xFFFF);
    REQUIRE(header.IsContentPresent(0));
    REQUIRE(header.IsContentPresent(0xFFFF));
    REQUIRE_FALSE(header.IsContentPresent(1));
    REQUIRE_FALSE(header.IsContentPresent(0x10000));
    REQUIRE_FALSE(header.IsContentPresent(std::numeric_limits<std::size_t>::max()));
}


TEST_CASE("Failed bundle CIA reload clears the complete stream", "[core][cia][tar]") {
    FileSys::CIAContainer container;
    REQUIRE_FALSE(container.OpenBundleCIA()->IsOpen());
    REQUIRE(container.LoadBundleMember(nullptr, false) != Loader::ResultStatus::Success);
    REQUIRE_FALSE(container.OpenBundleCIA()->IsOpen());
    REQUIRE_FALSE(container.HasBundleContent(0));
}
