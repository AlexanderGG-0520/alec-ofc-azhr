// Copyright 2026 Azahar Emulator Project
// Licensed under GPLv2 or any later version

#include <algorithm>
#include <array>
#include <limits>
#include <catch2/catch_test_macros.hpp>
#include "core/gdbstub/breakpoint_instruction.h"

TEST_CASE("GDB breakpoint instruction backup respects watchpoint boundaries", "[core][gdbstub]") {
    using namespace GDBStub;
    std::array<u8, 4> backup{1, 2, 3, 4};
    unsigned reads = 0;
    auto read = [&](u8* data, u32 size) {
        ++reads;
        std::fill_n(data, size, u8{0xaa});
    };
    for (auto type : {BreakpointType::Read, BreakpointType::Write, BreakpointType::Access}) {
        for (u32 size : {1U, 4U, 5U, 24U, 48U, std::numeric_limits<u32>::max()}) {
            CHECK(BackupBreakpointInstruction(type, size, backup, read));
        }
    }
    CHECK(reads == 0);
    CHECK((backup == std::array<u8, 4>{1, 2, 3, 4}));
    for (u32 size : {0U, 1U, 3U, 5U, 48U}) {
        CHECK_FALSE(BackupBreakpointInstruction(BreakpointType::Execute, size, backup, read));
    }
    CHECK(reads == 0);
    CHECK(BackupBreakpointInstruction(BreakpointType::Execute, 2, backup, read));
    CHECK((backup == std::array<u8, 4>{0xaa, 0xaa, 3, 4}));
    CHECK(BackupBreakpointInstruction(BreakpointType::Execute, 4, backup, read));
    CHECK((backup == std::array<u8, 4>{0xaa, 0xaa, 0xaa, 0xaa}));
    CHECK(reads == 2);
}
