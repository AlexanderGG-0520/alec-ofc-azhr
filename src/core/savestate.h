// Copyright 2020-2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

#pragma once

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <vector>
#include "common/common_types.h"

namespace Core {

struct SaveStateInfo {
    u32 slot;
    u64 time;
    enum class ValidationStatus {
        OK,
        RevisionMismatch,
        BuildMismatch,
    } status;
    std::string build_name;
    std::string build_version;
};

// First 36 bytes of the existing CST reserved area. No header size change.
constexpr std::array<u8, 4> BundleStateMarker{'B', 'N', 'D', 1};
using BundleStateDigest = std::array<u8, 32>;
inline bool MatchesBundleState(const std::array<u8, 168>& reserved, bool is_bundle,
                               const std::optional<BundleStateDigest>& digest) {
    const bool marked = std::equal(BundleStateMarker.begin(), BundleStateMarker.end(),
                                   reserved.begin());
    if (!is_bundle) {
        return !marked;
    }
    return marked && digest &&
           std::equal(digest->begin(), digest->end(), reserved.begin() + BundleStateMarker.size());
}

constexpr u32 SaveStateSlotCount = 11; // Maximum count of savestate slots

std::vector<SaveStateInfo> ListSaveStates(u64 program_id, u64 movie_id);

SaveStateInfo GetSaveStateInfo(u64 program_id, u64 movie_id, u32 slot);

} // namespace Core
