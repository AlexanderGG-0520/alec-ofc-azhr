// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace FileUtil::TarDetail {

constexpr std::size_t BlockSize = 512;
constexpr std::size_t MaxFiles = 50;
constexpr std::size_t MaxHeaders = 128;
using Block = std::array<std::uint8_t, BlockSize>;

struct Member {
    std::string name;
    std::size_t position;
    std::size_t size;
};

// Select a unique main ROM. Dependency names may be permitted for identification,
// but the loader must validate their actual contents before booting.
struct StandaloneRom {
    std::string name;
    bool ncsd;
    bool compressed;
};

inline std::optional<StandaloneRom> SelectStandaloneRom(std::span<const Member> members,
                                                         bool allow_dependencies = false) {
    std::optional<StandaloneRom> result;
    for (const auto& member : members) {
        if (member.name == "metadata") {
            continue;
        }
        std::string name = member.name;
        for (char& c : name) {
            if (c >= 'A' && c <= 'Z') {
                c = static_cast<char>(c + ('a' - 'A'));
            }
        }
        if (allow_dependencies && (name.ends_with(".cia") || name.ends_with(".zcia"))) {
            if (member.size == 0) {
                return std::nullopt;
            }
            continue;
        }
        const bool ncsd = name.ends_with(".cci") || name.ends_with(".3ds") ||
                          name.ends_with(".zcci");
        const bool ncch = name.ends_with(".cxi") || name.ends_with(".app") ||
                          name.ends_with(".zcxi");
        if (result || (!ncsd && !ncch) || member.size == 0) {
            return std::nullopt;
        }
        result = StandaloneRom{member.name, ncsd,
                               name.ends_with(".zcci") || name.ends_with(".zcxi")};
    }
    return result;
}

inline bool IsZero(const Block& block) {
    return std::ranges::all_of(block, [](auto byte) { return byte == 0; });
}

// Strict unsigned octal or GNU positive base-256. Reject overflow and negative values.
inline std::optional<std::uint64_t> Number(std::span<const std::uint8_t> bytes,
                                          bool allow_binary = false) {
    if (bytes.empty()) {
        return std::nullopt;
    }
    std::uint64_t result = 0;
    constexpr auto max = std::numeric_limits<std::uint64_t>::max();
    if (allow_binary && (bytes.front() & 0x80)) {
        if (bytes.front() & 0x40) {
            return std::nullopt;
        }
        result = bytes.front() & 0x3F;
        for (auto byte : bytes.subspan(1)) {
            if (result > (max - byte) / 256) {
                return std::nullopt;
            }
            result = result * 256 + byte;
        }
        return result;
    }
    std::size_t i = 0;
    while (i < bytes.size() && bytes[i] == ' ') {
        ++i;
    }
    const auto first = i;
    while (i < bytes.size() && bytes[i] >= '0' && bytes[i] <= '7') {
        const auto digit = bytes[i++] - '0';
        if (result > (max - digit) / 8) {
            return std::nullopt;
        }
        result = result * 8 + digit;
    }
    if (i == first) {
        return std::nullopt;
    }
    for (; i < bytes.size(); ++i) {
        if (bytes[i] != 0 && bytes[i] != ' ') {
            return std::nullopt;
        }
    }
    return result;
}

inline bool ChecksumValid(const Block& block) {
    const auto expected = Number(std::span{block}.subspan(148, 8));
    std::uint64_t sum = 0;
    for (std::size_t i = 0; i < block.size(); ++i) {
        sum += i >= 148 && i < 156 ? 32 : block[i];
    }
    return expected && *expected == sum;
}

inline bool FlatName(std::string_view name) {
    return !name.empty() && name != "." && name != ".." &&
           std::ranges::none_of(name, [](unsigned char c) {
               return c < 0x20 || c == 0x7F || c == '/' || c == '\\' || c == ':';
           });
}

// Read is a bounded random-access callback returning true only for a full block.
// No archive member is published before the complete index has been validated.
template <typename Read>
std::optional<std::vector<Member>> Scan(std::uint64_t archive_size, Read&& read) {
    constexpr auto max_offset = std::min<std::uint64_t>(
        std::numeric_limits<std::size_t>::max(), std::numeric_limits<std::int64_t>::max());
    if (archive_size > max_offset || archive_size < 2 * BlockSize) {
        return std::nullopt;
    }
    std::vector<Member> files;
    std::unordered_set<std::string> names;
    std::uint64_t offset = 0;
    std::size_t count = 0;
    Block block{};
    while (offset <= archive_size - BlockSize) {
        if (!read(static_cast<std::size_t>(offset), block)) {
            return std::nullopt;
        }
        if (IsZero(block)) {
            // The TAR end marker consists of two complete zero blocks.
            if (archive_size - offset < 2 * BlockSize ||
                !read(static_cast<std::size_t>(offset + BlockSize), block) || !IsZero(block)) {
                return std::nullopt;
            }
            return files.empty() ? std::nullopt : std::optional{std::move(files)};
        }
        if (++count > MaxHeaders || !ChecksumValid(block)) {
            return std::nullopt;
        }
        const auto size = Number(std::span{block}.subspan(124, 12), true);
        const auto position = offset + BlockSize;
        if (!size || *size > archive_size - position) {
            return std::nullopt;
        }
        const auto padding = (BlockSize - *size % BlockSize) % BlockSize;
        if (padding > archive_size - position - *size) {
            return std::nullopt;
        }
        const auto end = std::find(block.begin(), block.begin() + 100, 0);
        const std::string name(block.begin(), end);
        const auto type = block[156];
        if (type == 0 || type == '0') {
            // POSIX USTAR prefix is an additional path component. Do not flatten it.
            if (std::string_view(reinterpret_cast<const char*>(block.data() + 257), 6) ==
                    std::string_view("ustar\0", 6) &&
                block[345] != 0) {
                return std::nullopt;
            }
            if (!FlatName(name)) {
                return std::nullopt;
            }
            if (!name.starts_with(".")) {
                if (files.size() >= MaxFiles || !names.insert(name).second) {
                    return std::nullopt;
                }
                files.push_back({name, static_cast<std::size_t>(position),
                                 static_cast<std::size_t>(*size)});
            }
        } else if (type != '5' || *size != 0) {
            // No links, devices, sparse records, PAX or GNU long-name overrides.
            return std::nullopt;
        }
        offset = position + *size + padding;
    }
    return std::nullopt;
}

} // namespace FileUtil::TarDetail
