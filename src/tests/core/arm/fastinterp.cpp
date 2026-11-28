// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the misc/licenses/gplv2.txt file included.

#ifdef HAVE_FASTINTERP
#include <catch2/catch_test_macros.hpp>
#include "core/arm/fastinterp/fastinterp_flags.h"

using namespace Core::FastInterp;

TEST_CASE("FastInterp NZCV arithmetic and preserved flags", "[core][fastinterp]") {
    LazyFlags flags{};
    flags.op = FlagOp::Add;
    flags.operand1 = 0xFFFFFFFF;
    flags.operand2 = 1;
    flags.result = 0;
    REQUIRE(flags.GetPacked() == 0x60000000);
    REQUIRE(CondPassed(0, flags.GetPacked()));
    REQUIRE(CondPassed(2, flags.GetPacked()));
    flags.op = FlagOp::Add;
    flags.operand1 = 0x7FFFFFFF;
    flags.operand2 = 1;
    flags.result = 0x80000000;
    REQUIRE(flags.GetPacked() == 0x90000000);
    flags.op = FlagOp::Mov;
    flags.result = 0;
    flags.shifter_carry = 1;
    REQUIRE(flags.GetPacked() == 0x70000000);
    flags.op = FlagOp::Mul;
    flags.result = 1;
    REQUIRE(flags.GetPacked() == 0x30000000);
}

TEST_CASE("FastInterp conditional execution truth table", "[core][fastinterp]") {
    for (u32 f = 0; f < 16; ++f) {
        const u32 packed = f << 28;
        REQUIRE(CondPassed(0, packed) != CondPassed(1, packed));
        REQUIRE(CondPassed(2, packed) != CondPassed(3, packed));
        REQUIRE(CondPassed(8, packed) != CondPassed(9, packed));
        REQUIRE(CondPassed(10, packed) != CondPassed(11, packed));
        REQUIRE(CondPassed(12, packed) != CondPassed(13, packed));
        REQUIRE(CondPassed(14, packed));
    }
}
#endif
