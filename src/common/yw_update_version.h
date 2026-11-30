// Copyright 2026 Azahar Emulator Project
// Licensed under GPLv3 or any later version
#pragma once

#include <array>
#include <charconv>
#include <optional>
#include <string_view>

namespace Common::YwUpdate {

using Version = std::array<unsigned, 3>;

inline std::optional<Version> ParseYwVersion(std::string_view tag) {
    if (!tag.starts_with("yw-v")) return {};
    tag.remove_prefix(4);
    Version version{};
    for (std::size_t i = 0; i < version.size(); ++i) {
        const auto dot = tag.find('.');
        if ((i < 2 && dot == std::string_view::npos) ||
            (i == 2 && dot != std::string_view::npos)) return {};
        const auto part = tag.substr(0, dot);
        if (part.empty()) return {};
        const auto [end, error] = std::from_chars(part.data(), part.data() + part.size(), version[i]);
        if (error != std::errc{} || end != part.data() + part.size()) return {};
        if (i < 2) tag.remove_prefix(dot + 1);
    }
    return version;
}
} // namespace Common::YwUpdate
