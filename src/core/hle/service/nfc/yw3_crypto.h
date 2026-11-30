// Copyright 2026 mar1mo-41414; adapted from flipper-youkai-medal under MIT.
// See docs/third-party/flipper-youkai-medal-LICENSE for the full license.
#pragma once

#include <algorithm>
#include <array>
#include <span>
#include <cryptopp/aes.h>
#include <cryptopp/hmac.h>
#include <cryptopp/modes.h>
#include <cryptopp/sha.h>
#include "common/common_types.h"

namespace Service::NFC {

struct Yw3Keys {
    std::array<u8, 4> pwd{};
    std::array<u8, 16> key{};
    std::array<u8, 16> iv{};
};

inline Yw3Keys DeriveYw3Keys(const std::array<u8, 7>& uid) {
    constexpr std::array<u8, 10> key1{'S', 'j', 'q', 'j', 'E', '9', '0', 'z', '8', 'w'};
    constexpr std::array<u8, 10> key2{'b', 'Y', 'Y', 'w', '7', '5', 'K', 's', '9', 'K'};
    constexpr std::array<u8, 16> sbox{14, 2, 11, 7, 5, 0, 12, 8, 10, 13, 15, 4, 6, 3, 1, 9};
    std::array<u8, 32> first{}, second{};
    CryptoPP::HMAC<CryptoPP::SHA256>(key1.data(), key1.size())
        .CalculateDigest(first.data(), uid.data(), uid.size());
    for (auto& byte : first) {
        byte = static_cast<u8>((sbox[byte >> 4] << 4) | sbox[byte & 15]);
    }
    CryptoPP::HMAC<CryptoPP::SHA256>(key2.data(), key2.size())
        .CalculateDigest(second.data(), first.data(), first.size());
    Yw3Keys keys{};
    std::copy_n(second.begin() + 28, 4, keys.pwd.begin());
    std::copy_n(second.begin(), 16, keys.key.begin());
    std::copy_n(second.begin() + 24, 8, keys.iv.begin());
    std::copy(uid.begin(), uid.end(), keys.iv.begin() + 8);
    for (std::size_t i = 0; i < 15; ++i) {
        keys.iv[i] ^= second[i];
    }
    return keys;
}

inline bool Yw3PasswordMatches(const std::array<u8, 7>& uid, std::span<const u8> command) {
    if (command.size() != 5 || command[0] != 0x1b)
        return false;
    const auto keys = DeriveYw3Keys(uid);
    return std::equal(keys.pwd.begin(), keys.pwd.end(), command.begin() + 1);
}

inline std::array<u8, 48> Yw3Crypt(const Yw3Keys& keys, const std::array<u8, 48>& input) {
    std::array<u8, 48> output{};
    CryptoPP::CTR_Mode<CryptoPP::AES>::Encryption cipher;
    cipher.SetKeyWithIV(keys.key.data(), keys.key.size(), keys.iv.data());
    cipher.ProcessData(output.data(), input.data(), input.size());
    return output;
}

inline bool Yw3ChecksumsValid(const std::array<u8, 48>& plain) {
    for (std::size_t block = 0; block < plain.size(); block += 16) {
        u8 sum = 0;
        for (std::size_t i = 0; i < 15; ++i) {
            sum = static_cast<u8>(sum + plain[block + i]);
        }
        if (sum != plain[block + 15])
            return false;
    }
    return true;
}
} // namespace Service::NFC
