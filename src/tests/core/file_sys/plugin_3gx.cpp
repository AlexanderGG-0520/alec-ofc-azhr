// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

#include <array>
#include <cstddef>
#include <limits>
#include "core/file_sys/ivfc_archive.h"
#include "core/file_sys/plugin_3gx.h"
#include <catch2/catch_test_macros.hpp>

TEST_CASE("3GX file section ranges are bounded", "[core][file_sys][plugin_3gx]") {
    using FileSys::IsValid3GXFileRange;

    REQUIRE(IsValid3GXFileRange(100, 0, 100));
    REQUIRE(IsValid3GXFileRange(100, 100, 0));
    REQUIRE(IsValid3GXFileRange(100, 20, 80));
    REQUIRE_FALSE(IsValid3GXFileRange(100, 101, 0));
    REQUIRE_FALSE(IsValid3GXFileRange(100, 99, 2));
    REQUIRE_FALSE(IsValid3GXFileRange(100, std::numeric_limits<u64>::max(), 4));
}

TEST_CASE("3GX header sizes preserve v2 and validate v3", "[core][file_sys][plugin_3gx]") {
    using FileSys::Get3GXHeaderSize;
    std::array<u8, 0xA0> bytes{};
    std::memcpy(bytes.data(), FileSys::THREE_GX_MAGIC_V2, 8);
    bytes[12] = 0xFF; // V2 reserved bytes are not a header size.
    bytes[13] = 0xFF;
    REQUIRE(Get3GXHeaderSize(bytes) == std::size_t{0x94});
    REQUIRE(Get3GXHeaderSize(std::span<const u8>{bytes}.first(0x94)) == std::size_t{0x94});
    REQUIRE_FALSE(Get3GXHeaderSize(std::span<const u8>{bytes}.first(0x93)));

    std::memcpy(bytes.data(), FileSys::THREE_GX_MAGIC_V3, 8);
    bytes[13] = 0;
    bytes[12] = 0x94; // No extension fields.
    REQUIRE(Get3GXHeaderSize(bytes) == std::size_t{0x94});
    bytes[12] = 0x9C;
    REQUIRE(Get3GXHeaderSize(bytes) == std::size_t{0x9C});
    REQUIRE_FALSE(Get3GXHeaderSize(std::span<const u8>{bytes}.first(0x9B)));
    bytes[12] = 0x98; // Partial built-in-data field pair.
    REQUIRE_FALSE(Get3GXHeaderSize(bytes));
    bytes[12] = 0x93;
    REQUIRE_FALSE(Get3GXHeaderSize(bytes));
    bytes[12] = 0xA0; // Complete forward-compatible extension.
    REQUIRE(Get3GXHeaderSize(bytes) == std::size_t{0xA0});
    bytes[12] = 0xA1;
    REQUIRE_FALSE(Get3GXHeaderSize(bytes));
    bytes[7] = '4';
    REQUIRE_FALSE(Get3GXHeaderSize(bytes));
}

TEST_CASE("3GX built-in snapshot backing reads are bounded", "[core][file_sys][plugin_3gx]") {
    FileSys::IVFCFileInMemory backend({0x11, 0x22, 0x33, 0x44}, 1, 2,
                                    std::make_unique<FileSys::DefaultDelayGenerator>());
    std::array<u8, 4> output{};
    REQUIRE(backend.GetSize() == 2);
    const auto read = backend.Read(1, output.size(), output.data());
    REQUIRE(read.Succeeded());
    REQUIRE(*read == 1);
    REQUIRE(output[0] == 0x33);
    REQUIRE(output[1] == 0);
    REQUIRE(*backend.Read(2, output.size(), output.data()) == 0);
    REQUIRE(*backend.Read(std::numeric_limits<u64>::max(), output.size(), output.data()) == 0);
    REQUIRE(*backend.Read(0, 0, output.data()) == 0);
    REQUIRE_FALSE(backend.SetSize(100));

    FileSys::IVFCFileInMemory invalid({0x11}, 1, 2,
                                    std::make_unique<FileSys::DefaultDelayGenerator>());
    REQUIRE(*invalid.Read(0, output.size(), output.data()) == 0);
}
