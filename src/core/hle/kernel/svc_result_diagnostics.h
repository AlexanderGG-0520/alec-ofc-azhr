// Copyright 2026 Azahar Emulator Project contributors
// Licensed under GPLv2 or any later version.

#pragma once

#include "core/hle/result.h"

namespace Kernel {

// Preserve the existing guest ABI: this is a failed process lookup, not an emulator failure.
constexpr Result OpenProcessTargetNotFound(24, ErrorModule::OS, ErrorSummary::WrongArgument,
                                           ErrorLevel::Permanent);

constexpr bool IsOpenProcessTargetNotFound(u32 svc_id, u32 result) {
    return svc_id == 0x33 && result == OpenProcessTargetNotFound.raw;
}

static_assert(OpenProcessTargetNotFound.raw == 0xD9001818);

} // namespace Kernel
