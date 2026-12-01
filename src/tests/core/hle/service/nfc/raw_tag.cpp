// Copyright 2026 Azahar Emulator Project
// Licensed under GPLv2 or any later version

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <catch2/catch_test_macros.hpp>
#include <cryptopp/sha.h>
#include "core/hle/service/nfc/raw_tag.h"
#include "core/hle/service/nfc/yc_aura_catalog.h"
#include "core/hle/service/nfc/yc_game_profile.h"
#include "core/hle/service/nfc/yw3_crypto.h"

TEST_CASE("Raw NFC diagnostic profiles and FAST_READ", "[core][nfc][raw]") {
    using namespace Service::NFC;
    const auto blank = MakeDiagnosticRawTag("1");
    const auto yc = MakeDiagnosticRawTag("yc-header");
    const auto derived = MakeDiagnosticRawTag("yw3-derived");
    const auto zero = MakeDiagnosticRawTag("yw3-zero");
    REQUIRE(blank);
    REQUIRE(yc);
    REQUIRE(derived);
    REQUIRE(zero);
    const std::array<u8, 7> uid{0x04, 0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc};
    std::array<u8, 48> encrypted{};
    std::copy_n(zero->begin() + 6 * 4, encrypted.size(), encrypted.begin());
    const auto plain = Yw3Crypt(DeriveYw3Keys(uid), encrypted);
    CHECK(std::all_of(plain.begin(), plain.end(), [](u8 b) { return b == 0; }));
    CHECK(Yw3ChecksumsValid(plain));
    for (std::size_t i = 0; i < zero->size(); ++i) {
        if (i < 6 * 4 || i >= 18 * 4) CHECK((*zero)[i] == (*derived)[i]);
    }
    CHECK_FALSE(MakeDiagnosticRawTag(""));
    CHECK_FALSE(MakeDiagnosticRawTag("unknown"));
    const std::array<u8, 12> header{0xf5, 0x10, 0x12, 0x00, 0x42, 0x41,
                                    0x42, 0x4f, 0x00, 0x01, 0x00, 0x01};
    CHECK(std::equal(header.begin(), header.end(), yc->begin() + 12));
    CHECK(std::equal(header.begin(), header.end(), derived->begin() + 12));
    CHECK((*derived)[0x29 * 4 + 3] == 6);
    CHECK(((*derived)[0x2a * 4] & 0x80) != 0);
    CHECK_FALSE(RawTagFastRead(*derived, 0, 42, 180));
    CHECK(RawTagFastRead(*derived, 0, 42, 180, true));
    CHECK((*blank)[12] == 0xe1);
    CHECK((*blank)[16] == 0xfe);
    for (std::size_t i = 0; i < blank->size(); ++i) {
        if (i < 12 || i >= 24) {
            CHECK((*blank)[i] == (*yc)[i]);
        }
    }
    for (const auto* tag : {&*blank, &*yc}) {
        CHECK((*tag)[3] == (0x88 ^ (*tag)[0] ^ (*tag)[1] ^ (*tag)[2]));
        CHECK((*tag)[8] == ((*tag)[4] ^ (*tag)[5] ^ (*tag)[6] ^ (*tag)[7]));
    }
    REQUIRE(RawTagFastRead(*yc, 0, 5, 24));
    CHECK(RawTagFastRead(*yc, 0, 5, 24)->size() == 24);
    REQUIRE(RawTagFastRead(*yc, 0, 42, 180));
    CHECK(RawTagFastRead(*yc, 0, 42, 180)->size() == 172);
    CHECK(RawTagFastRead(*yc, 44, 44, 4)->size() == 4);
    CHECK(RawTagFastRead(*yc, 0, 44, 180)->size() == 180);
    CHECK_FALSE(RawTagFastRead(*yc, 5, 4, 180));
    CHECK_FALSE(RawTagFastRead(*yc, 0, 45, 184));
    CHECK_FALSE(RawTagFastRead(*yc, 0, 5, 23));
}

TEST_CASE("YW3 public key derivation vector", "[core][nfc][yw3]") {
    using namespace Service::NFC;
    const std::array<u8, 7> uid{0x04, 0x70, 0xbc, 0xc2, 0xdb, 0x64, 0x81};
    const auto keys = DeriveYw3Keys(uid);
    auto different_uid = uid;
    different_uid[6] ^= 1;
    CHECK(DeriveYw3Keys(different_uid).key != keys.key);
    std::array<u8, 32> pwd_digest{};
    CryptoPP::SHA256().CalculateDigest(pwd_digest.data(), keys.pwd.data(), keys.pwd.size());
    const std::array<u8, 32> expected_digest{0xf8, 0x2b, 0x9f, 0x98, 0x08, 0x56, 0x92, 0xeb,
                                             0xb6, 0xc0, 0xf4, 0x14, 0xf6, 0x34, 0x1d, 0xcd,
                                             0x52, 0xf4, 0x5e, 0xb8, 0xd7, 0xc4, 0x4f, 0xd6,
                                             0x70, 0x44, 0xaf, 0xd8, 0x2b, 0x5e, 0x88, 0xd7};
    CHECK(pwd_digest == expected_digest);
    RawTagAuthentication auth;
    const RawTagCredentials credentials{keys.pwd, {0xbe, 0xef}};
    std::array<u8, 5> command{0x1b};
    std::copy(keys.pwd.begin(), keys.pwd.end(), command.begin() + 1);
    CHECK(auth.Authenticate(command, 2, credentials).status == RawAuthStatus::Success);
    command[4] ^= 1;
    CHECK(auth.Authenticate(command, 2, credentials).status == RawAuthStatus::Failed);
    std::array<u8, 48> plain{};
    for (std::size_t i = 0; i < 48; i += 16) {
        plain[i] = static_cast<u8>(i + 1);
        plain[i + 15] = plain[i];
    }
    CHECK(Yw3ChecksumsValid(plain));
    const auto encrypted = Yw3Crypt(keys, plain);
    CHECK(encrypted != plain);
    CHECK(Yw3Crypt(keys, encrypted) == plain);
    for (std::size_t offset : {0U, 16U, 32U}) {
        auto corrupted = plain;
        corrupted[offset] ^= 1;
        CHECK_FALSE(Yw3ChecksumsValid(corrupted));
    }
}

TEST_CASE("Synthetic nonzero identifier profile has valid checksums", "[core][nfc][raw]") {
    using namespace Service::NFC;
    const auto tag = MakeDiagnosticRawTag("yw3-id-probe");
    REQUIRE(tag);
    const std::array<u8, 7> uid{0x04, 0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc};
    const auto keys = DeriveYw3Keys(uid);
    std::array<u8, 48> encrypted{};
    std::copy_n(tag->begin() + 24, encrypted.size(), encrypted.begin());
    const auto plain = Yw3Crypt(keys, encrypted);
    CHECK(plain[4] == '0');
    CHECK(plain[5] == '0');
    CHECK(plain[6] == '1');
    CHECK(Yw3ChecksumsValid(plain));
    CHECK(plain[0x1c] == 0);
    CHECK(plain[0x1d] == 0);
    CHECK(plain[0x2c] == 0);
    CHECK(plain[0x2d] == 0);
}

TEST_CASE("Synthetic aura profiles differ only in aura and checksum", "[core][nfc][raw]") {
    using namespace Service::NFC;
    const auto baseline = MakeDiagnosticRawTag("yw3-id-probe");
    REQUIRE(baseline);
    const std::array<u8, 7> uid{0x04, 0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc};
    const auto keys = DeriveYw3Keys(uid);
    auto decrypt = [&](const RawTagMemory& tag) {
        std::array<u8, 48> encrypted{};
        std::copy_n(tag.begin() + 24, encrypted.size(), encrypted.begin());
        return Yw3Crypt(keys, encrypted);
    };
    const auto base_plain = decrypt(*baseline);
    for (const auto& [profile, aura] : {std::pair{"yw3-aura-tenkuu", 82},
                                        std::pair{"yw3-aura-daichi", 84},
                                        std::pair{"yw3-aura-bouken", 67}}) {
        const auto tag = MakeDiagnosticRawTag(profile);
        REQUIRE(tag);
        const auto plain = decrypt(*tag);
        CHECK(Yw3ChecksumsValid(plain));
        for (std::size_t i = 0; i < plain.size(); ++i) {
            if (i == 0x1d || i == 0x2d || i == 0x1f || i == 0x2f) {
                CHECK(plain[i] == aura);
            } else {
                CHECK(plain[i] == base_plain[i]);
            }
        }
        for (std::size_t i = 0; i < tag->size(); ++i) {
            if (i < 24 || i >= 72) CHECK((*tag)[i] == (*baseline)[i]);
        }
    }
}

TEST_CASE("Synthetic raw tag writes enforce protection and isolate images", "[core][nfc][raw]") {
    using namespace Service::NFC;
    RawTagImage first{*MakeDiagnosticRawTag("yw3-aura-tenkuu"), false};
    RawTagImage second = first;
    const auto original = first.memory;
    const std::array<u8, 6> command{0xa2, 0x0e, 1, 2, 3, 4};
    CHECK(RawTagWrite(first, command, false) == RawWriteStatus::Protected);
    CHECK(first.memory == original);
    CHECK(RawTagWrite(first, std::span(command).first(5), true) == RawWriteStatus::Invalid);
    CHECK(first.memory == original);
    CHECK(RawTagWrite(first, command, true, 0) == RawWriteStatus::Invalid);
    CHECK(first.memory == original);
    auto invalid = command;
    invalid[1] = 45;
    CHECK(RawTagWrite(first, invalid, true) == RawWriteStatus::Invalid);
    CHECK(first.memory == original);
    invalid[1] = 9;
    CHECK(RawTagWrite(first, invalid, true) == RawWriteStatus::Unsupported);
    CHECK(first.memory == original);
    first.memory[2 * 4 + 3] |= 1 << (0x0e - 8);
    const auto locked = first.memory;
    CHECK(RawTagWrite(first, command, true) == RawWriteStatus::Locked);
    CHECK(first.memory == locked);
    first.memory = original;
    first.memory[0x28 * 4] |= 1;
    auto dynamic = command;
    dynamic[1] = 0x10;
    const auto dynamic_locked = first.memory;
    CHECK(RawTagWrite(first, dynamic, true) == RawWriteStatus::Locked);
    CHECK(first.memory == dynamic_locked);
    first.memory = original;
    CHECK(RawTagWrite(first, command, true) == RawWriteStatus::Success);
    const auto result = RawTagFastRead(first.memory, 0x0e, 0x0e, 4, true);
    REQUIRE(result);
    CHECK(*result == std::vector<u8>{1, 2, 3, 4});
    CHECK(second.memory == original);
    RawTagImage unprotected{*MakeDiagnosticRawTag("1"), false};
    CHECK(RawTagWrite(unprotected, command, false) == RawWriteStatus::Success);
    second.imported = true;
    CHECK(RawTagWrite(second, command, true) == RawWriteStatus::Unsupported);
    CHECK(second.memory == original);

    // Model the observed third-block then second-block page update order.
    RawTagImage updated{original, false};
    const std::array<u8, 7> uid{0x04, 0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc};
    const auto keys = DeriveYw3Keys(uid);
    std::array<u8, 48> encrypted{};
    std::copy_n(original.begin() + 24, encrypted.size(), encrypted.begin());
    auto plain = Yw3Crypt(keys, encrypted);
    plain[0x1d] = plain[0x2d] = plain[0x1f] = plain[0x2f] = 0;
    const auto replacement = Yw3Crypt(keys, plain);
    for (u8 page : {0x0e, 0x0f, 0x10, 0x11, 0x0a, 0x0b, 0x0c, 0x0d}) {
        std::array<u8, 6> write{0xa2, page};
        std::copy_n(replacement.begin() + (page - 6) * 4, 4, write.begin() + 2);
        CHECK(RawTagWrite(updated, write, true) == RawWriteStatus::Success);
    }
    std::copy_n(updated.memory.begin() + 24, encrypted.size(), encrypted.begin());
    CHECK(Yw3Crypt(keys, encrypted) == plain);
    CHECK(Yw3ChecksumsValid(plain));
}

TEST_CASE("Virtual YC files retain separate writable tag contents", "[core][nfc][raw]") {
    using namespace Service::NFC;
    const auto path = (std::filesystem::temp_directory_path() /
                       ("azahar-yc-" + std::to_string(std::chrono::steady_clock::now()
                                                           .time_since_epoch().count()))).string();
    auto image = *MakeDiagnosticRawTag("yw3-aura-daichi");
    REQUIRE(SaveVirtualYc(path, image));
    CHECK(LoadVirtualYc(path) == image);
    image[0x0a * 4] ^= 0x80;
    REQUIRE(SaveVirtualYc(path, image));
    CHECK(LoadVirtualYc(path) == image);
    CHECK_FALSE(LoadVirtualYc(path + ".missing"));
    const std::array<u8, 6> write{0xa2, 0x0a, 1, 2, 3, 4};
    RawTagImage persisted{image, false, path};
    REQUIRE(RawTagWrite(persisted, write, true) == RawWriteStatus::Success);
    CHECK(LoadVirtualYc(path) == persisted.memory);
    RawTagImage tag{image, false, path + "/missing"};
    CHECK(RawTagWrite(tag, write, true) == RawWriteStatus::IoError);
    CHECK(tag.memory == image);
    std::filesystem::remove(path);
}

TEST_CASE("Synthetic YC aura values round trip with distinct UIDs", "[core][nfc][raw]") {
    using namespace Service::NFC;
    for (u16 aura = 1; aura <= 97; ++aura) {
        const std::array<u8, 7> uid{4, 1, 2, 3, 4, 5, static_cast<u8>(aura)};
        const auto image = MakeVirtualYcTag(aura, uid);
        REQUIRE(image);
        CHECK(GetVirtualYcAura(*image) == aura);
        CHECK((*image)[3] == (0x88 ^ uid[0] ^ uid[1] ^ uid[2]));
        CHECK((*image)[8] == (uid[3] ^ uid[4] ^ uid[5] ^ uid[6]));
        std::array<u8, 48> encrypted{};
        std::copy_n(image->begin() + 24, encrypted.size(), encrypted.begin());
        const auto plain = Yw3Crypt(DeriveYw3Keys(uid), encrypted);
        CHECK(Yw3ChecksumsValid(plain));
        CHECK((plain[0x1c] << 8 | plain[0x1d]) == aura);
        CHECK((plain[0x2c] << 8 | plain[0x2d]) == aura);
    }
}

TEST_CASE("YWB2 Yo-ki catalog preserves master numbering", "[core][nfc][raw]") {
    using namespace Service::NFC;
    CHECK(Ywb2AuraName(0).empty());
    CHECK(Ywb2AuraName(98).empty());
    CHECK(Ywb2AuraName(65535).empty());
    CHECK(Ywb2AuraName(1) == u8"しゃくねつ");
    CHECK(Ywb2AuraName(19) == u8"ひかり");
    CHECK(Ywb2AuraName(11) == u8"えんま");
    CHECK(Ywb2AuraName(50) == u8"神えんま");
    CHECK(Ywb2AuraName(67) == u8"ぼうけん");
    CHECK(Ywb2AuraName(82) == u8"てんくう");
    CHECK(Ywb2AuraName(84) == u8"だいち");
    CHECK(Ywb2AuraName(97) == u8"ふういん");
    CHECK(Ywb2AuraName(24) == u8"極・ゴッド");
    CHECK(Ywb2AuraName(58) == u8"だいひほう");
    CHECK(Ywb2AuraName(65) == u8"ミステリー");
    CHECK(Ywb2AuraName(72) == u8"シャドウ");
    unsigned verified = 0;
    unsigned outside_public_list = 0;
    for (u16 id = 1; id <= ywb2_aura_names.size(); ++id) {
        CHECK_FALSE(Ywb2AuraName(id).empty());
        verified += IsYwb2AuraUnlockVerified(id);
        outside_public_list += IsYwb2AuraOutsidePublicList(id);
        for (u16 other = 1; other < id; ++other) {
            CHECK(Ywb2AuraName(id) != Ywb2AuraName(other));
        }
    }
    CHECK(verified == 4);
    CHECK(IsYwb2AuraUnlockVerified(72));
    CHECK(outside_public_list == 4);
}

TEST_CASE("YC game profiles recognize only the five Japanese application IDs", "[core][nfc][raw]") {
    using namespace Service::NFC;
    CHECK(GetYcGameProfile(0x0004000000191000ULL) == YcGameProfile::Yw3Sushi);
    CHECK(GetYcGameProfile(0x0004000000191100ULL) == YcGameProfile::Yw3Tempura);
    CHECK(GetYcGameProfile(0x00040000001AF400ULL) == YcGameProfile::Yw3Sukiyaki);
    CHECK(GetYcGameProfile(0x00040000001C9400ULL) == YcGameProfile::Ywb2Sword);
    CHECK(GetYcGameProfile(0x00040000001C9C00ULL) == YcGameProfile::Ywb2Magnum);
    CHECK(GetYcGameProfile(0x0004000E001AF400ULL) == YcGameProfile::Unknown);
    CHECK(GetYcGameProfile(0x0004000000155100ULL) == YcGameProfile::Unknown);
    CHECK(GetYcGameProfile(0) == YcGameProfile::Unknown);
    CHECK(IsYw3Profile(YcGameProfile::Yw3Sushi));
    CHECK(IsYw3Profile(YcGameProfile::Yw3Tempura));
    CHECK(IsYw3Profile(YcGameProfile::Yw3Sukiyaki));
    CHECK_FALSE(IsYw3Profile(YcGameProfile::Ywb2Sword));
    CHECK_FALSE(IsYw3Profile(YcGameProfile::Ywb2Magnum));
    CHECK_FALSE(IsYw3Profile(YcGameProfile::Unknown));
}

TEST_CASE("Virtual YC generation preserves the verified diagnostic profiles", "[core][nfc][raw]") {
    using namespace Service::NFC;
    constexpr std::array<u8, 7> uid{0x04, 0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc};
    CHECK(MakeVirtualYcTag(67, uid) == MakeDiagnosticRawTag("yw3-aura-bouken"));
    CHECK(MakeVirtualYcTag(82, uid) == MakeDiagnosticRawTag("yw3-aura-tenkuu"));
    CHECK(MakeVirtualYcTag(84, uid) == MakeDiagnosticRawTag("yw3-aura-daichi"));
    CHECK(MakeVirtualYcTag(0, uid) == MakeDiagnosticRawTag("yw3-id-probe"));

    // The protocol field is 16-bit BE; this does not imply the game accepts this number.
    const auto wide = MakeVirtualYcTag(0x1234, uid);
    REQUIRE(wide);
    CHECK(GetVirtualYcAura(*wide) == 0x1234);
    auto invalid_uid = uid;
    invalid_uid[0] = 0;
    CHECK_FALSE(MakeVirtualYcTag(82, invalid_uid));
}

TEST_CASE("Virtual YC duplication retains the aura with an independent UID", "[core][nfc][raw]") {
    using namespace Service::NFC;
    constexpr std::array<u8, 7> source_uid{4, 1, 2, 3, 4, 5, 6};
    constexpr std::array<u8, 7> copy_uid{4, 6, 5, 4, 3, 2, 1};
    for (const u16 number : {0, 82, 97, 999, 0x1234}) {
        const auto source = MakeVirtualYcTag(number, source_uid);
        REQUIRE(source);
        const auto aura = GetVirtualYcAura(*source);
        REQUIRE(aura == number);
        const auto copy = MakeVirtualYcTag(*aura, copy_uid);
        REQUIRE(copy);
        CHECK(copy != source);
        CHECK(GetVirtualYcAura(*copy) == number);
        CHECK(GetVirtualYcAura(*source) == number);
        CHECK((*copy)[1] == copy_uid[1]);
        CHECK((*source)[1] == source_uid[1]);
    }
}

TEST_CASE("All YWB2 master numbers survive a persisted synthetic consumption cycle",
          "[core][nfc][raw]") {
    using namespace Service::NFC;
    const auto path = (std::filesystem::temp_directory_path() /
                       ("azahar-yc-consumption-" + std::to_string(
                           std::chrono::steady_clock::now().time_since_epoch().count())))
                          .string();
    struct Cleanup {
        const std::string& path;
        ~Cleanup() {
            std::error_code ec;
            std::filesystem::remove(path, ec);
        }
    } cleanup{path};

    // This exercises the tag protocol and persistence, not the game's unlock conditions.
    constexpr std::array<u8, 8> pages{0x0e, 0x0f, 0x10, 0x11, 0x0a, 0x0b, 0x0c, 0x0d};
    for (u16 aura = 1; aura <= 97; ++aura) {
        const std::array<u8, 7> uid{4, 1, 2, 3, 4, 5, static_cast<u8>(aura)};
        const auto initial = MakeVirtualYcTag(aura, uid);
        const auto empty = MakeVirtualYcTag(0, uid);
        REQUIRE(initial);
        REQUIRE(empty);
        REQUIRE(SaveVirtualYc(path, *initial));
        const auto loaded = LoadVirtualYc(path);
        REQUIRE(loaded == initial);
        RawTagImage image{*loaded, false, path};

        const auto keys = DeriveYw3Keys(uid);
        const RawTagCredentials credentials{keys.pwd, {0xbe, 0xef}};
        RawTagAuthentication authentication;
        std::array<u8, 5> auth_command{0x1b};
        std::copy(keys.pwd.begin(), keys.pwd.end(), auth_command.begin() + 1);
        REQUIRE(authentication.Authenticate(auth_command, 2, credentials).status ==
                RawAuthStatus::Success);
        const auto before = RawTagFastRead(image.memory, 0, 0x2a, 172,
                                          authentication.IsAuthenticated());
        REQUIRE(before);
        CHECK(before->size() == 172);
        CHECK(GetVirtualYcAura(image.memory) == aura);

        for (const u8 page : pages) {
            std::array<u8, 6> command{0xa2, page};
            std::copy_n(empty->begin() + page * raw_page_size, raw_page_size,
                        command.begin() + 2);
            REQUIRE(RawTagWrite(image, command, authentication.IsAuthenticated()) ==
                    RawWriteStatus::Success);
            CHECK(LoadVirtualYc(path) == image.memory);
        }

        authentication.Reset();
        const auto reopened = LoadVirtualYc(path);
        REQUIRE(reopened == empty);
        CHECK(GetVirtualYcAura(*reopened) == 0);
        CHECK_FALSE(RawTagFastRead(*reopened, 0, 0x2a, 172,
                                   authentication.IsAuthenticated()));
        REQUIRE(authentication.Authenticate(auth_command, 2, credentials).status ==
                RawAuthStatus::Success);
        const auto after = RawTagFastRead(*reopened, 0, 0x2a, 172,
                                         authentication.IsAuthenticated());
        REQUIRE(after);
        CHECK(std::equal(after->begin(), after->end(), empty->begin()));
    }
}

TEST_CASE("YW3 AES CTR uses the standard counter order", "[core][nfc][yw3]") {
    using namespace Service::NFC;
    Yw3Keys keys{};
    keys.key = {0x2b, 0x7e, 0x15, 0x16, 0x28, 0xae, 0xd2, 0xa6,
                0xab, 0xf7, 0x15, 0x88, 0x09, 0xcf, 0x4f, 0x3c};
    keys.iv = {0xf0, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7,
               0xf8, 0xf9, 0xfa, 0xfb, 0xfc, 0xfd, 0xfe, 0xff};
    std::array<u8, 48> plain{};
    constexpr std::array<u8, 16> first{0x6b, 0xc1, 0xbe, 0xe2, 0x2e, 0x40, 0x9f, 0x96,
                                       0xe9, 0x3d, 0x7e, 0x11, 0x73, 0x93, 0x17, 0x2a};
    constexpr std::array<u8, 16> expected{0x87, 0x4d, 0x61, 0x91, 0xb6, 0x20, 0xe3, 0x26,
                                          0x1b, 0xef, 0x68, 0x64, 0x99, 0x0d, 0xb6, 0xce};
    std::copy(first.begin(), first.end(), plain.begin());
    const auto cipher = Yw3Crypt(keys, plain);
    CHECK(std::equal(expected.begin(), expected.end(), cipher.begin()));
}

TEST_CASE("Raw NFC file loading preserves bytes and rejects invalid images", "[core][nfc][raw]") {
    using namespace Service::NFC;
    const auto path = std::filesystem::temp_directory_path() /
                      ("azahar-nfc-test-" +
                       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const auto fixture = *MakeDiagnosticRawTag("1");
    const auto write = [&](const RawTagMemory& data, std::size_t size) {
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        file.write(reinterpret_cast<const char*>(data.data()), size);
        REQUIRE(file.good());
    };
    RawTagMemory imported{};
    write(fixture, fixture.size());
    CHECK(ReadRawTagImageFile(path.string(), imported) == RawTagFileResult::Success);
    CHECK(imported == fixture);
    auto invalid = fixture;
    invalid[3] ^= 1;
    write(invalid, invalid.size());
    CHECK(ReadRawTagImageFile(path.string(), imported) == RawTagFileResult::InvalidUid);
    invalid = fixture;
    invalid[8] ^= 1;
    write(invalid, invalid.size());
    CHECK(ReadRawTagImageFile(path.string(), imported) == RawTagFileResult::InvalidUid);
    write(fixture, fixture.size() - 1);
    CHECK(ReadRawTagImageFile(path.string(), imported) == RawTagFileResult::ReadError);
    std::filesystem::remove(path);
    CHECK(ReadRawTagImageFile(path.string(), imported) == RawTagFileResult::ReadError);
}

TEST_CASE("Diagnostic raw NFC authentication and read protection", "[core][nfc][raw]") {
    using namespace Service::NFC;
    // Synthetic test values, unrelated to real tags.
    const RawTagCredentials credentials{{0x10, 0x20, 0x30, 0x40}, {0xa0, 0xb0}};
    REQUIRE(ParseDiagnosticRawCredentials("10203040", "a0b0"));
    CHECK(ParseDiagnosticRawCredentials("10203040", "a0b0")->pwd == credentials.pwd);
    CHECK(ParseDiagnosticRawCredentials("10203040", "a0b0")->pack == credentials.pack);
    CHECK_FALSE(ParseDiagnosticRawCredentials("1020304", "a0b0"));
    CHECK_FALSE(ParseDiagnosticRawCredentials("1020304z", "a0b0"));
    CHECK_FALSE(ParseDiagnosticRawCredentials("10203040", ""));
    RawTagAuthentication auth;
    const std::array<u8, 5> correct{0x1b, 0x10, 0x20, 0x30, 0x40};
    const std::array<u8, 5> wrong{0x1b, 0x10, 0x20, 0x30, 0x41};
    const std::array<u8, 4> short_cmd{0x1b, 0x10, 0x20, 0x30};
    CHECK(auth.Authenticate(correct, 2, std::nullopt).status == RawAuthStatus::Unavailable);
    CHECK(auth.Authenticate(short_cmd, 2, credentials).status == RawAuthStatus::InvalidArgument);
    CHECK(auth.Authenticate(correct, 1, credentials).status == RawAuthStatus::InvalidArgument);
    CHECK(auth.Authenticate(wrong, 2, credentials).status == RawAuthStatus::Failed);
    CHECK_FALSE(auth.IsAuthenticated());
    const auto result = auth.Authenticate(correct, 2, credentials);
    CHECK(result.status == RawAuthStatus::Success);
    CHECK(result.pack == credentials.pack);
    CHECK(auth.IsAuthenticated());
    CHECK(auth.Authenticate(wrong, 2, credentials).status == RawAuthStatus::Failed);
    CHECK_FALSE(auth.IsAuthenticated());
    CHECK(auth.Authenticate(correct, 2, credentials).status == RawAuthStatus::Success);
    auto tag = *MakeDiagnosticRawTag("1");
    tag[0x29 * 4 + 3] = 4; // AUTH0
    tag[0x2a * 4] = 0x80;  // PROT
    std::fill(tag.begin() + 0x2b * 4, tag.end(), 0xaa);
    CHECK(RawTagFastRead(tag, 0, 3, 16, false));
    CHECK_FALSE(RawTagFastRead(tag, 3, 4, 8, false));
    CHECK(RawTagFastRead(tag, 3, 4, 8, auth.IsAuthenticated()));
    const auto secret_pages = RawTagFastRead(tag, 0x2b, 0x2c, 8, true);
    REQUIRE(secret_pages);
    CHECK(std::all_of(secret_pages->begin(), secret_pages->end(), [](u8 x) { return x == 0; }));
    auth.Reset();
    CHECK_FALSE(auth.IsAuthenticated());
    CHECK_FALSE(RawTagFastRead(tag, 4, 4, 4, auth.IsAuthenticated()));
    tag[0x2a * 4] = 0; // write-only protection does not prevent reading
    CHECK(RawTagFastRead(tag, 4, 4, 4, false));
}


TEST_CASE("YW3 and YWB2 catalogs share names but not the sealing number", "[core][nfc][raw]") {
    using namespace Service::NFC;
    for (u16 index = 1; index <= 96; ++index) {
        CHECK(AuraNumberForCatalogIndex(index, true) == index);
        CHECK(AuraNumberForCatalogIndex(index, false) == index);
        CHECK(Yw3AuraName(index) == Ywb2AuraName(index));
    }
    CHECK(AuraNumberForCatalogIndex(97, true) == 999);
    CHECK(AuraNumberForCatalogIndex(97, false) == 97);
    CHECK(Yw3AuraName(999) == Ywb2AuraName(97));
    CHECK(Yw3AuraName(97).empty());
    CHECK(Ywb2AuraName(999).empty());
    CHECK(Yw3AuraName(0).empty());
    CHECK(Yw3AuraName(998).empty());
    CHECK(Yw3AuraName(1000).empty());
    CHECK(AuraNumberForCatalogIndex(0, true) == 0);
    CHECK(AuraNumberForCatalogIndex(98, false) == 0);
    CHECK(IsYw3AuraUnlockVerified(82));
    CHECK_FALSE(IsYw3AuraUnlockVerified(999));
    constexpr std::array<u8, 7> uid{4, 1, 2, 3, 4, 5, 6};
    const auto tag = MakeVirtualYcTag(999, uid);
    REQUIRE(tag);
    CHECK(GetVirtualYcAura(*tag) == 999);
    std::array<u8, 48> encrypted{};
    std::copy_n(tag->begin() + 24, encrypted.size(), encrypted.begin());
    const auto plain = Yw3Crypt(DeriveYw3Keys(uid), encrypted);
    CHECK(Yw3ChecksumsValid(plain));
    CHECK(plain[0x1c] == 0x03);
    CHECK(plain[0x1d] == 0xe7);
    CHECK(plain[0x2c] == 0x03);
    CHECK(plain[0x2d] == 0xe7);
}
