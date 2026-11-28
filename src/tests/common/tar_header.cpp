// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

#include <cstdio>
#include <cstring>
#include <catch2/catch_test_macros.hpp>
#include "common/tar_header.h"

using namespace FileUtil::TarDetail;

namespace {
void UpdateChecksum(Block& block) {
    std::fill_n(block.begin() + 148, 8, ' ');
    unsigned sum = 0;
    for (auto byte : block) {
        sum += byte;
    }
    char checksum[8]{};
    std::snprintf(checksum, sizeof(checksum), "%06o", sum);
    std::memcpy(block.data() + 148, checksum, 7);
}

Block Header(const char* name, unsigned size, char type = '0') {
    Block result{};
    std::memcpy(result.data(), name, std::strlen(name));
    char length[12]{};
    std::snprintf(length, sizeof(length), "%011o", size);
    std::memcpy(result.data() + 124, length, sizeof(length));
    result[156] = type;
    UpdateChecksum(result);
    return result;
}

auto Read(const std::vector<Block>& blocks) {
    return Scan(blocks.size() * BlockSize, [&](std::size_t offset, Block& target) {
        if (offset % BlockSize != 0 || offset / BlockSize >= blocks.size()) {
            return false;
        }
        target = blocks[offset / BlockSize];
        return true;
    });
}
} // namespace

TEST_CASE("Bundle TAR indexes complete bounded members", "[common][tar]") {
    const std::vector<Block> archive{Header("game.3ds", 513), {}, {},
                                     Header("update.zcia", 1), {}, {}, {}};
    const auto files = Read(archive);
    REQUIRE(files);
    REQUIRE(files->size() == 2);
    REQUIRE((*files)[0].position == 512);
    REQUIRE((*files)[0].size == 513);
    REQUIRE((*files)[1].name == "update.zcia");
    REQUIRE((*files)[1].position == 2048);
}

TEST_CASE("Bundle TAR rejects invalid header, size and termination", "[common][tar]") {
    auto header = Header("game.cci", 1);
    header[0] ^= 1;
    REQUIRE_FALSE(Read({header, {}, {}, {}}));
    REQUIRE_FALSE(Read({Header("game.cci", 4096), {}, {}, {}}));
    REQUIRE_FALSE(Read({Header("game.cci", 1), {}, {}}));
    auto overflow = Header("game.cci", 1);
    std::fill_n(overflow.begin() + 124, 12, 0xFF);
    UpdateChecksum(overflow);
    REQUIRE_FALSE(Read({overflow, {}, {}, {}}));
    auto positive_overflow = Header("game.cci", 1);
    positive_overflow[124] = 0x81;
    std::fill_n(positive_overflow.begin() + 125, 11, 0);
    UpdateChecksum(positive_overflow);
    REQUIRE_FALSE(Read({positive_overflow, {}, {}, {}}));
    std::array<std::uint8_t, 12> size{};
    size[0] = 0x80;
    size[7] = 1;
    REQUIRE(Number(size, true) == (std::uint64_t{1} << 32));
}

TEST_CASE("Bundle TAR rejects duplicate names and unsafe member types", "[common][tar]") {
    REQUIRE_FALSE(Read({Header("game.cci", 0), Header("game.cci", 0), {}, {}}));
    REQUIRE_FALSE(Read({Header("../game.cci", 0), {}, {}}));
    REQUIRE_FALSE(Read({Header("game.cci", 0, '2'), {}, {}}));
    REQUIRE_FALSE(Read({Header("pax", 0, 'x'), Header("game.cci", 0), {}, {}}));
    std::vector<Block> many;
    for (std::size_t i = 0; i <= MaxFiles; ++i) {
        many.push_back(Header(("file" + std::to_string(i)).c_str(), 0));
    }
    many.resize(many.size() + 2);
    REQUIRE_FALSE(Read(many));
}
