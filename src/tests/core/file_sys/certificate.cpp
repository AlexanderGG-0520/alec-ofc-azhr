// Copyright 2026 Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

#include <array>
#include <cstring>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include "core/file_sys/certificate.h"
#include "core/file_sys/signature.h"
#include "core/hw/rsa/rsa.h"

TEST_CASE("Certificate parsing preserves the signed body and rejects truncated input",
          "[core][file_sys][certificate]") {
    // Synthetic RSA-2048/SHA-256 certificate; structurally valid, not trusted.
    std::vector<u8> bytes(0x300);
    const u32_be signature_type = FileSys::SignatureType::Rsa2048Sha256;
    std::memcpy(bytes.data(), &signature_type, sizeof(signature_type));
    FileSys::Certificate::Body body{};
    body.key_type = FileSys::Certificate::PublicKeyType::RSA_2048;
    body.issuer[0] = 'R';
    body.name[0] = 'X';
    std::memcpy(bytes.data() + 0x140, &body, sizeof(body));
    bytes.back() = 0x7A; // Padding is part of the signed body.

    FileSys::Certificate cert;
    REQUIRE(cert.Load(bytes) == bytes.size());
    REQUIRE(cert.GetFullName() == "R-X");
    REQUIRE(cert.GetSignedData().size() == bytes.size() - 0x140);
    REQUIRE(cert.Serialize() == bytes);
    REQUIRE_FALSE(cert.VerifySignature(FileSys::SignatureType::EcdsaSha256, {}, {}));
    REQUIRE(cert.Load(std::span<const u8>{bytes}.first(bytes.size() - 1)) == 0);
    REQUIRE_FALSE(cert.IsValid());
    REQUIRE(cert.Serialize().empty());
    REQUIRE(cert.Load(bytes, bytes.size() + 1) == 0);
}

TEST_CASE("RSA verification rejects unavailable and malformed keys", "[core][crypto]") {
    const std::array<u8, 1> message{0x12};
    const std::array<u8, 1> signature{0x34};
    REQUIRE_FALSE(HW::RSA::RsaSlot{}.Verify(message, signature));
    const HW::RSA::RsaSlot invalid({0}, {0});
    REQUIRE_FALSE(invalid.Verify(message, signature));
}
