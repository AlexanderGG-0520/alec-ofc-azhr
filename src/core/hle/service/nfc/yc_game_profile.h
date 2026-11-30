// Copyright 2026 Azahar Emulator Project
// Licensed under GPLv2 or any later version
#pragma once

#include "common/common_types.h"

namespace Service::NFC {

enum class YcGameProfile {
    Unknown,
    Yw3Sushi,
    Yw3Tempura,
    Yw3Sukiyaki,
    Ywb2Sword,
    Ywb2Magnum,
};

// Japanese application title IDs, not update or DLC IDs.
// Identification alone does not establish NFC compatibility.
constexpr YcGameProfile GetYcGameProfile(u64 title_id) {
    switch (title_id) {
    case 0x0004000000191000ULL:
        return YcGameProfile::Yw3Sushi;
    case 0x0004000000191100ULL:
        return YcGameProfile::Yw3Tempura;
    case 0x00040000001AF400ULL:
        return YcGameProfile::Yw3Sukiyaki;
    case 0x00040000001C9400ULL:
        return YcGameProfile::Ywb2Sword;
    case 0x00040000001C9C00ULL:
        return YcGameProfile::Ywb2Magnum;
    default:
        return YcGameProfile::Unknown;
    }
}

constexpr bool IsYw3Profile(YcGameProfile profile) {
    return profile == YcGameProfile::Yw3Sushi || profile == YcGameProfile::Yw3Tempura ||
           profile == YcGameProfile::Yw3Sukiyaki;
}

} // namespace Service::NFC
