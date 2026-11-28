// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

#pragma once

#include <charconv>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <locale>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>

namespace AndroidGameConfig {

// Construct the filename from the native loader's numeric title ID only.
inline std::string RelativePath(std::uint64_t title_id) {
    if (title_id == 0) {
        return {};
    }
    std::ostringstream name;
    name.imbue(std::locale::classic());
    name << "custom/" << std::uppercase << std::hex << std::setw(16) << std::setfill('0')
         << title_id << ".ini";
    return name.str();
}

// A malformed override is ignored, not substituted with a compiled default.
// Reject partial parses, overflow, nonfinite floats and out-of-range values.
template <typename T>
std::optional<T> Parse(std::string_view raw, T min, T max) {
    if constexpr (std::is_same_v<T, bool>) {
        if (raw == "1" || raw == "true" || raw == "True" || raw == "TRUE") {
            return true;
        }
        if (raw == "0" || raw == "false" || raw == "False" || raw == "FALSE") {
            return false;
        }
        return std::nullopt;
    } else if constexpr (std::is_enum_v<T>) {
        using Underlying = std::underlying_type_t<T>;
        const auto value = Parse<Underlying>(raw, static_cast<Underlying>(min),
                                            static_cast<Underlying>(max));
        return value ? std::optional<T>{static_cast<T>(*value)} : std::nullopt;
    } else {
        T value{};
        if (raw.empty()) {
            return std::nullopt;
        }
        if constexpr (std::is_integral_v<T>) {
            const auto result = std::from_chars(raw.data(), raw.data() + raw.size(), value);
            if (result.ec != std::errc{} || result.ptr != raw.data() + raw.size()) {
                return std::nullopt;
            }
        } else {
            static_assert(std::is_floating_point_v<T>);
            std::istringstream input{std::string(raw)};
            input.imbue(std::locale::classic());
            input >> std::noskipws >> value;
            if (!input || !input.eof() || !std::isfinite(value)) {
                return std::nullopt;
            }
        }
        if (value < min || value > max) {
            return std::nullopt;
        }
        return value;
    }
}

struct FrameLimit {
    bool custom{};
    double value{};
};

// The Android toggle and numeric speed are independent INI keys. An override
// of either must inherit the other global value, including when globally off.
inline FrameLimit ResolveFrameLimit(bool global_enabled, double global_limit,
                                    std::optional<bool> enabled,
                                    std::optional<double> limit) {
    return {enabled.has_value() || limit.has_value(),
            enabled.value_or(global_enabled) ? limit.value_or(global_limit) : 0.0};
}

} // namespace AndroidGameConfig
