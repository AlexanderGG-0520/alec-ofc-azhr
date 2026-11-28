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

// Installation bundles contain only CIA/ZCIA members plus optional metadata.
// This is a shape check, not an authorization or content validation.
inline bool IsCIAInstallBundle(std::span<const Member> members) {
    std::size_t cias = 0;
    if (members.size() > MaxFiles) {
        return false;
    }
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
        if (member.size == 0 || (!name.ends_with(".cia") && !name.ends_with(".zcia"))) {
            return false;
        }
        ++cias;
    }
    return cias != 0;
}

enum class BundleKind { NCSD, NCCH, CIA };

// Determine the outer format from the member names, not from the output path.
inline std::optional<BundleKind> ClassifyBundle(std::span<const Member> members) {
    if (members.empty() || members.size() > MaxFiles) {
        return std::nullopt;
    }
    if (IsCIAInstallBundle(members)) {
        return BundleKind::CIA;
    }
    if (const auto rom = SelectStandaloneRom(members, true)) {
        return rom->ncsd ? BundleKind::NCSD : BundleKind::NCCH;
    }
    return std::nullopt;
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

// Portable extraction names are deliberately stricter than the read-only index.
// Avoid case-fold aliases, Windows device names, alternate data streams,
// trailing spaces/dots, and filesystem-dependent Unicode normalization.
inline std::optional<std::string> PortableNameKey(std::string_view name) {
    if (!FlatName(name) || name.size() > 100 || name.front() == '.' ||
        name.back() == '.' || name.back() == ' ') {
        return std::nullopt;
    }
    std::string key;
    key.reserve(name.size());
    for (unsigned char c : name) {
        if (c >= 0x7F || c == '<' || c == '>' || c == '"' || c == '|' ||
            c == '?' || c == '*') {
            return std::nullopt;
        }
        key.push_back(static_cast<char>(c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c));
    }
    auto stem = std::string_view{key}.substr(0, key.find('.'));
    while (!stem.empty() && stem.back() == ' ') {
        stem.remove_suffix(1);
    }
    if (stem == "con" || stem == "prn" || stem == "aux" || stem == "nul" ||
        (stem.size() == 4 && (stem.starts_with("com") || stem.starts_with("lpt")) &&
         stem.back() >= '0' && stem.back() <= '9')) {
        return std::nullopt;
    }
    return key;
}

// Standard USTAR numeric fields; positive GNU base-256 for sizes >= 8 GiB.
inline bool WriteOctal(std::span<std::uint8_t> field, std::uint64_t value) {
    if (field.size() < 2) {
        return false;
    }
    std::fill(field.begin(), field.end(), std::uint8_t{'0'});
    field.back() = 0;
    for (std::size_t i = field.size() - 1; i > 0; --i) {
        field[i - 1] = static_cast<std::uint8_t>('0' + value % 8);
        value /= 8;
    }
    return value == 0;
}

inline std::optional<Block> MakeRegularHeader(std::string_view name, std::uint64_t size) {
    if (!PortableNameKey(name) || size > std::numeric_limits<std::int64_t>::max()) {
        return std::nullopt;
    }
    Block block{};
    std::copy(name.begin(), name.end(), block.begin());
    WriteOctal(std::span{block}.subspan(100, 8), 0644);
    WriteOctal(std::span{block}.subspan(108, 8), 0);
    WriteOctal(std::span{block}.subspan(116, 8), 0);
    auto size_field = std::span{block}.subspan(124, 12);
    if (!WriteOctal(size_field, size)) {
        std::fill(size_field.begin(), size_field.end(), std::uint8_t{0});
        for (std::size_t i = size_field.size(); i > 1; --i) {
            size_field[i - 1] = static_cast<std::uint8_t>(size & 0xFF);
            size >>= 8;
        }
        size_field.front() = 0x80;
    }
    WriteOctal(std::span{block}.subspan(136, 12), 0);
    std::fill_n(block.begin() + 148, 8, std::uint8_t{' '});
    block[156] = '0';
    constexpr std::array<std::uint8_t, 8> magic{'u', 's', 't', 'a', 'r', 0, '0', '0'};
    std::copy(magic.begin(), magic.end(), block.begin() + 257);
    std::uint64_t checksum = 0;
    for (auto byte : block) {
        checksum += byte;
    }
    WriteOctal(std::span{block}.subspan(148, 7), checksum);
    return block;
}

inline bool ValidatePortableNames(std::span<const Member> members) {
    if (members.empty() || members.size() > MaxFiles) {
        return false;
    }
    std::unordered_set<std::string> names;
    for (const auto& member : members) {
        auto key = PortableNameKey(member.name);
        if (!key || !names.insert(*key).second) {
            return false;
        }
    }
    return true;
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
