// Copyright 2026 Azahar Emulator Project
// Licensed under GPLv2 or any later version
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "common/common_types.h"
#include "common/file_util.h"

namespace Service::NFC {

constexpr std::size_t raw_page_size = 4;
constexpr std::size_t raw_page_count = 45;
using RawTagMemory = std::array<u8, raw_page_size * raw_page_count>;

// Versioned, synthetic-only file. The raw NFC dump import remains read-only.
inline constexpr std::array<u8, 8> virtual_yc_magic{'A','Z','Y','C','0','0','0','1'};

inline bool SaveVirtualYc(const std::string& path, const RawTagMemory& memory) {
    static std::atomic<u64> serial{};
    const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto tmp = path + ".tmp-" + std::to_string(suffix) + "-" + std::to_string(serial++);
    FileUtil::IOFile file(tmp, "wb");
    if (!file.IsOpen()) return false;
    const bool written = file.WriteBytes(virtual_yc_magic.data(), virtual_yc_magic.size()) ==
                             virtual_yc_magic.size() &&
                         file.WriteBytes(memory.data(), memory.size()) == memory.size() &&
                         file.Flush();
    const bool closed = file.Close();
    if (!written || !closed || !FileUtil::Rename(tmp, path)) {
        FileUtil::Delete(tmp);
        return false;
    }
    return true;
}

inline std::optional<RawTagMemory> LoadVirtualYc(const std::string& path) {
    FileUtil::IOFile file(path, "rb");
    std::array<u8, 8> magic{};
    RawTagMemory data{};
    if (!file.IsOpen() || file.GetSize() != magic.size() + data.size() ||
        file.ReadBytes(magic.data(), magic.size()) != magic.size() || magic != virtual_yc_magic ||
        file.ReadBytes(data.data(), data.size()) != data.size() ||
        data[3] != (0x88 ^ data[0] ^ data[1] ^ data[2]) ||
        data[8] != (data[4] ^ data[5] ^ data[6] ^ data[7])) return std::nullopt;
    return data;
}

struct RawTagImage {
    RawTagMemory memory{};
    bool imported{};
    std::string virtual_path;
};

enum class RawWriteStatus { Success, Invalid, Unsupported, Protected, Locked, IoError };

inline RawWriteStatus RawTagWrite(RawTagImage& image, std::span<const u8> command,
                                  bool authenticated, std::size_t output_capacity = 1) {
    if (command.size() != 6 || command[0] != 0xa2 || command[1] >= raw_page_count ||
        output_capacity < 1) {
        return RawWriteStatus::Invalid;
    }
    const auto page = command[1];
    if (image.imported || page < 0x0a || page > 0x11) {
        return RawWriteStatus::Unsupported;
    }
    if (!authenticated && page >= image.memory[0x29 * raw_page_size + 3]) {
        return RawWriteStatus::Protected;
    }
    const bool locked = page < 0x10
                            ? (image.memory[2 * raw_page_size + 3] & (1U << (page - 8))) != 0
                            : (image.memory[0x28 * raw_page_size] & 1U) != 0;
    if (locked) {
        return RawWriteStatus::Locked;
    }
    auto updated = image.memory;
    std::copy_n(command.begin() + 2, raw_page_size, updated.begin() + page * raw_page_size);
    if (!image.virtual_path.empty() && !SaveVirtualYc(image.virtual_path, updated)) {
        return RawWriteStatus::IoError;
    }
    image.memory = updated;
    return RawWriteStatus::Success;
}

struct RawTagCredentials {
    std::array<u8, 4> pwd;
    std::array<u8, 2> pack;
};

inline std::optional<RawTagCredentials> ParseDiagnosticRawCredentials(std::string_view pwd,
                                                                      std::string_view pack) {
    const auto parse = [](std::string_view text, auto& output) {
        if (text.size() != output.size() * 2) {
            return false;
        }
        const auto nibble = [](char c) -> int {
            if (c >= '0' && c <= '9')
                return c - '0';
            if (c >= 'a' && c <= 'f')
                return c - 'a' + 10;
            if (c >= 'A' && c <= 'F')
                return c - 'A' + 10;
            return -1;
        };
        for (std::size_t i = 0; i < output.size(); ++i) {
            const int hi = nibble(text[i * 2]);
            const int lo = nibble(text[i * 2 + 1]);
            if (hi < 0 || lo < 0)
                return false;
            output[i] = static_cast<u8>((hi << 4) | lo);
        }
        return true;
    };
    RawTagCredentials result{};
    if (!parse(pwd, result.pwd) || !parse(pack, result.pack))
        return std::nullopt;
    return result;
}

enum class RawAuthStatus { Unavailable, InvalidArgument, Failed, Success };
struct RawAuthResult {
    RawAuthStatus status;
    std::array<u8, 2> pack{};
};

class RawTagAuthentication {
public:
    RawAuthResult Authenticate(std::span<const u8> command, std::size_t capacity,
                               const std::optional<RawTagCredentials>& credentials) {
        if (command.size() != 5 || command[0] != 0x1b || capacity < 2) {
            authenticated = false;
            return {RawAuthStatus::InvalidArgument};
        }
        if (!credentials) {
            authenticated = false;
            return {RawAuthStatus::Unavailable};
        }
        authenticated =
            std::equal(credentials->pwd.begin(), credentials->pwd.end(), command.begin() + 1);
        if (!authenticated) {
            return {RawAuthStatus::Failed};
        }
        return {RawAuthStatus::Success, credentials->pack};
    }
    void Reset() {
        authenticated = false;
    }
    bool IsAuthenticated() const {
        return authenticated;
    }

private:
    bool authenticated{};
};

enum class RawTagFileResult { Success, ReadError, InvalidUid };

inline RawTagFileResult ReadRawTagImageFile(const std::string& path, RawTagMemory& data) {
    FileUtil::IOFile file(path, "rb");
    if (!file.IsOpen() || file.GetSize() != data.size() ||
        file.ReadBytes(data.data(), data.size()) != data.size()) {
        return RawTagFileResult::ReadError;
    }
    if (data[3] != (0x88 ^ data[0] ^ data[1] ^ data[2]) ||
        data[8] != (data[4] ^ data[5] ^ data[6] ^ data[7])) {
        return RawTagFileResult::InvalidUid;
    }
    return RawTagFileResult::Success;
}

// Synthetic test data only; neither profile is a real YC medal dump.
std::optional<RawTagMemory> MakeDiagnosticRawTag(std::string_view profile);
std::optional<RawTagMemory> MakeVirtualYcTag(u16 aura, const std::array<u8, 7>& uid);
std::optional<u16> GetVirtualYcAura(const RawTagMemory& memory);

inline bool RawTagReadProtected(const RawTagMemory& data, std::size_t last, bool authenticated) {
    return !authenticated && (data[0x2a * raw_page_size] & 0x80) != 0 &&
           last >= data[0x29 * raw_page_size + 3];
}

inline std::optional<std::vector<u8>> RawTagFastRead(const RawTagMemory& data, std::size_t first,
                                                     std::size_t last, std::size_t capacity,
                                                     bool authenticated = false) {
    if (first > last || last >= raw_page_count) {
        return std::nullopt;
    }
    const auto length = (last - first + 1) * raw_page_size;
    if (length > capacity || RawTagReadProtected(data, last, authenticated)) {
        return std::nullopt;
    }
    const auto offset = first * raw_page_size;
    std::vector<u8> result(data.begin() + offset, data.begin() + offset + length);
    for (std::size_t i = 0; i < length; ++i) {
        if (offset + i >= 0x2b * raw_page_size) {
            result[i] = 0;
        }
    }
    return result;
}
} // namespace Service::NFC
