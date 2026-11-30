// Copyright 2026 Azahar Emulator Project
// Licensed under GPLv2 or any later version
#pragma once

#include <array>
#include "core/gdbstub/gdbstub.h"

namespace GDBStub {
// Only execution breakpoints overwrite guest instructions and need a backup.
template <typename Reader>
bool BackupBreakpointInstruction(BreakpointType type, u32 length, std::array<u8, 4>& backup,
                                 Reader&& read) {
    if (type != BreakpointType::Execute) {
        return true;
    }
    if (length != 2 && length != backup.size()) {
        return false;
    }
    read(backup.data(), length);
    return true;
}
} // namespace GDBStub
