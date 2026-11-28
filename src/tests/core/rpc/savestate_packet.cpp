// Copyright 2026 Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

#include <limits>
#include <catch2/catch_test_macros.hpp>
#include "core/rpc/packet.h"

TEST_CASE("Savestate RPC accepts only correctly sized state requests", "[core][rpc][savestate]") {
    using namespace Core::RPC;
    PacketHeader header{CURRENT_VERSION, 1, PacketType::SaveState, 8};
    REQUIRE(IsValidSaveStateRequest(header));
    header.packet_type = PacketType::LoadState;
    REQUIRE(IsValidSaveStateRequest(header));
    header.packet_size = 4;
    REQUIRE_FALSE(IsValidSaveStateRequest(header));
    header.packet_size = 12;
    REQUIRE_FALSE(IsValidSaveStateRequest(header));
    header.packet_size = 8;
    header.version = CURRENT_VERSION + 1;
    REQUIRE_FALSE(IsValidSaveStateRequest(header));
    header.version = CURRENT_VERSION;
    header.packet_type = PacketType::ReadMemory;
    REQUIRE_FALSE(IsValidSaveStateRequest(header));
}

TEST_CASE("RPC reply sizes cannot exceed packet storage", "[core][rpc]") {
    using namespace Core::RPC;
    REQUIRE(IsValidReplyDataSize(0));
    REQUIRE(IsValidReplyDataSize(MAX_PACKET_DATA_SIZE));
    REQUIRE_FALSE(IsValidReplyDataSize(MAX_PACKET_DATA_SIZE + 1));
    REQUIRE_FALSE(IsValidReplyDataSize(std::numeric_limits<u32>::max() - MIN_PACKET_SIZE + 1));
    REQUIRE_FALSE(IsValidReplyDataSize(std::numeric_limits<u32>::max()));
}
