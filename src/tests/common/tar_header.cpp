// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <cstring>
#include <catch2/catch_test_macros.hpp>
#include "common/tar_header.h"
#include "common/tar_file.h"
#include "common/file_derived.h"
#include "core/savestate.h"
#include "core/file_sys/ncch_container.h"
#include "core/loader/loader.h"

using namespace FileUtil::TarDetail;

namespace {
void UpdateChecksum(Block& block) {
    std::fill_n(block.begin() + 148, 8, std::uint8_t{' '});
    unsigned sum = 0;
    for (auto byte : block) {
        sum += byte;
    }
    char checksum[8]{};
    std::snprintf(checksum, sizeof(checksum), "%06o", sum);
    std::memcpy(block.data() + 148, checksum, 7);
}

Block Header(const char* name, unsigned size, char type = '0') {
    Block result{};
    std::memcpy(result.data(), name, std::strlen(name));
    char length[12]{};
    std::snprintf(length, sizeof(length), "%011o", size);
    std::memcpy(result.data() + 124, length, sizeof(length));
    result[156] = type;
    UpdateChecksum(result);
    return result;
}

auto Read(const std::vector<Block>& blocks) {
    return Scan(blocks.size() * BlockSize, [&](std::size_t offset, Block& target) {
        if (offset % BlockSize != 0 || offset / BlockSize >= blocks.size()) {
            return false;
        }
        target = blocks[offset / BlockSize];
        return true;
    });
}
} // namespace

TEST_CASE("Bundle TAR indexes complete bounded members", "[common][tar]") {
    const std::vector<Block> archive{Header("game.3ds", 513), {}, {},
                                     Header("update.zcia", 1), {}, {}, {}};
    const auto files = Read(archive);
    REQUIRE(files);
    REQUIRE(files->size() == 2);
    REQUIRE((*files)[0].position == 512);
    REQUIRE((*files)[0].size == 513);
    REQUIRE((*files)[1].name == "update.zcia");
    REQUIRE((*files)[1].position == 2048);
}

TEST_CASE("Bundle TAR rejects invalid header, size and termination", "[common][tar]") {
    auto header = Header("game.cci", 1);
    header[0] ^= 1;
    REQUIRE_FALSE(Read({header, {}, {}, {}}));
    REQUIRE_FALSE(Read({Header("game.cci", 4096), {}, {}, {}}));
    REQUIRE_FALSE(Read({Header("game.cci", 1), {}, {}}));
    auto overflow = Header("game.cci", 1);
    std::fill_n(overflow.begin() + 124, 12, std::uint8_t{0xFF});
    UpdateChecksum(overflow);
    REQUIRE_FALSE(Read({overflow, {}, {}, {}}));
    auto positive_overflow = Header("game.cci", 1);
    positive_overflow[124] = 0x81;
    std::fill_n(positive_overflow.begin() + 125, 11, std::uint8_t{0});
    UpdateChecksum(positive_overflow);
    REQUIRE_FALSE(Read({positive_overflow, {}, {}, {}}));
    std::array<std::uint8_t, 12> size{};
    size[0] = 0x80;
    size[7] = 1;
    REQUIRE(Number(size, true) == (std::uint64_t{1} << 32));
}

TEST_CASE("Bundle TAR rejects duplicate names and unsafe member types", "[common][tar]") {
    REQUIRE_FALSE(Read({Header("game.cci", 0), Header("game.cci", 0), {}, {}}));
    REQUIRE_FALSE(Read({Header("../game.cci", 0), {}, {}}));
    REQUIRE_FALSE(Read({Header("game.cci", 0, '2'), {}, {}}));
    REQUIRE_FALSE(Read({Header("pax", 0, 'x'), Header("game.cci", 0), {}, {}}));
    std::vector<Block> many;
    for (std::size_t i = 0; i <= MaxFiles; ++i) {
        many.push_back(Header(("file" + std::to_string(i)).c_str(), 0));
    }
    many.resize(many.size() + 2);
    REQUIRE_FALSE(Read(many));
}


TEST_CASE("Stage 2 bundle selection is unambiguous and standalone", "[common][tar]") {
    const std::vector<Member> plain{{"metadata", 512, 12}, {"game.3DS", 1536, 512}};
    const auto selected = SelectStandaloneRom(plain);
    REQUIRE(selected);
    REQUIRE(selected->name == "game.3DS");
    REQUIRE(selected->ncsd);
    REQUIRE_FALSE(selected->compressed);

    const std::vector<Member> compressed{{"game.zcxi", 512, 512}};
    const auto zcxi = SelectStandaloneRom(compressed);
    REQUIRE(zcxi);
    REQUIRE_FALSE(zcxi->ncsd);
    REQUIRE(zcxi->compressed);

    const std::vector<Member> zcci{{"game.zcci", 512, 512}};
    REQUIRE(SelectStandaloneRom(zcci)->ncsd);
    REQUIRE(SelectStandaloneRom(zcci)->compressed);
    REQUIRE_FALSE(SelectStandaloneRom(std::vector<Member>{{"game.cci", 512, 0}}));
    REQUIRE_FALSE(SelectStandaloneRom(std::vector<Member>{{"metadata", 512, 12}}));
    REQUIRE_FALSE(SelectStandaloneRom(std::vector<Member>{{"game.cci", 512, 512},
                                                          {"other.cxi", 1536, 512}}));
    REQUIRE_FALSE(SelectStandaloneRom(std::vector<Member>{{"game.cci", 512, 512},
                                                          {"update.zcia", 1536, 512}}));
    REQUIRE_FALSE(SelectStandaloneRom(std::vector<Member>{{"game.cci", 512, 512},
                                                          {"dlc.cia", 1536, 512}}));
    REQUIRE_FALSE(SelectStandaloneRom(std::vector<Member>{{"game.bcci", 512, 512}}));
}


TEST_CASE("Bundle identification may allow dependencies without granting access", "[common][tar]") {
    const std::vector<Member> update{{"metadata", 512, 12}, {"game.cci", 1536, 512},
                                     {"update.ZCIA", 2560, 512}};
    REQUIRE_FALSE(SelectStandaloneRom(update));
    const auto main = SelectStandaloneRom(update, true);
    REQUIRE(main);
    REQUIRE(main->name == "game.cci");
    REQUIRE_FALSE(SelectStandaloneRom(std::vector<Member>{{"update.cia", 512, 512}}, true));
    REQUIRE_FALSE(SelectStandaloneRom(std::vector<Member>{{"game.cci", 512, 512},
                                                          {"update.cia", 1536, 0}}, true));
    REQUIRE_FALSE(SelectStandaloneRom(std::vector<Member>{{"game.cci", 512, 512},
                                                          {"second.cxi", 1536, 512}}, true));
    REQUIRE_FALSE(SelectStandaloneRom(std::vector<Member>{{"game.cci", 512, 512},
                                                          {"unknown.bin", 1536, 512}}, true));
}


TEST_CASE("Generated TAR headers round trip through strict reader", "[common][tar]") {
    const auto header = MakeRegularHeader("game.cci", 513);
    REQUIRE(header);
    REQUIRE(ChecksumValid(*header));
    REQUIRE(Number(std::span{*header}.subspan(124, 12), true) == std::uint64_t{513});
    const auto members = Read({*header, {}, {}, {}, {}});
    REQUIRE(members);
    REQUIRE(members->size() == 1);
    REQUIRE(members->front().name == "game.cci");
    REQUIRE(members->front().size == 513);
    const auto large = MakeRegularHeader("large.zcia", std::uint64_t{1} << 33);
    REQUIRE(large);
    REQUIRE(ChecksumValid(*large));
    REQUIRE(Number(std::span{*large}.subspan(124, 12), true) == (std::uint64_t{1} << 33));
    REQUIRE_FALSE(MakeRegularHeader("game.cci", std::numeric_limits<std::uint64_t>::max()));
}

TEST_CASE("TAR size encoding switches at the octal limit", "[common][tar]") {
    constexpr std::uint64_t binary_min = std::uint64_t{1} << 33;
    const auto octal = MakeRegularHeader("game.cci", binary_min - 1);
    REQUIRE(octal);
    REQUIRE(ChecksumValid(*octal));
    const auto octal_field = std::span{*octal}.subspan(124, 12);
    REQUIRE(Number(octal_field) == binary_min - 1);
    REQUIRE(octal_field.front() == '7');
    REQUIRE(octal_field.back() == 0);

    const auto binary = MakeRegularHeader("game.cci", binary_min);
    REQUIRE(binary);
    REQUIRE(ChecksumValid(*binary));
    const auto binary_field = std::span{*binary}.subspan(124, 12);
    constexpr std::array<std::uint8_t, 12> expected{0x80, 0, 0, 0, 0, 0,
                                                     0, 2, 0, 0, 0, 0};
    REQUIRE(std::ranges::equal(binary_field, expected));
    REQUIRE_FALSE(Number(binary_field));
    REQUIRE(Number(binary_field, true) == binary_min);
}

TEST_CASE("Portable TAR output rejects aliases and unsafe names", "[common][tar]") {
    REQUIRE(PortableNameKey("Game.CCI") == "game.cci");
    for (const auto* name : {"../game.cci", "a/b", "a:b", "a\\b", ".hidden", "game.",
                             "game ", "CON.cia", "NUL", "COM1.cci", "LPT9.cxi",
                             "CON .cia", "a?b", "a*b", "a|b", "a<b"}) {
        REQUIRE_FALSE(PortableNameKey(name));
        REQUIRE_FALSE(MakeRegularHeader(name, 1));
    }
    REQUIRE_FALSE(PortableNameKey(std::string(101, 'a')));
    REQUIRE_FALSE(ValidatePortableNames(std::vector<Member>{{"game.cci", 0, 1},
                                                             {"GAME.CCI", 0, 1}}));
    REQUIRE(ValidatePortableNames(std::vector<Member>{{"game.cci", 0, 1},
                                                       {"update.cia", 0, 1}}));
}


namespace {
namespace fs = std::filesystem;

std::string HostPath(const fs::path& path) {
    const auto utf8 = path.u8string();
    return std::string(utf8.begin(), utf8.end());
}

struct TempTarDirectory {
    fs::path path;
    TempTarDirectory() {
        const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
        for (unsigned attempt = 0; attempt < 32; ++attempt) {
            auto candidate = fs::temp_directory_path() /
                             ("azahar-tar-" + std::to_string(now) + "-" +
                              std::to_string(attempt));
            std::error_code ec;
            if (fs::create_directory(candidate, ec)) {
                path = std::move(candidate);
                return;
            }
        }
    }
    ~TempTarDirectory() {
        if (!path.empty()) {
            std::error_code ec;
            fs::remove_all(path, ec);
        }
    }
};

std::string ReadHostFile(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>{file}, {});
}
} // namespace

TEST_CASE("TAR creation and extraction preserve bytes and refuse overwrite", "[common][tar]") {
    TempTarDirectory temp;
    REQUIRE_FALSE(temp.path.empty());
    const auto source = temp.path / "source.bin";
    const std::string payload(513, 'x');
    {
        std::ofstream file(source, std::ios::binary);
        file.write(payload.data(), payload.size());
        REQUIRE(file.good());
    }
    const std::vector<FileUtil::TarSource> files{{"game.cci", HostPath(source)},
                                                {"update.cia", HostPath(source)}};
    const auto archive = temp.path / "game.bcci";
    const auto extracted = temp.path / "extracted";
    REQUIRE(FileUtil::CreateTarArchive(HostPath(archive), files));
    const auto before = ReadHostFile(archive);
    REQUIRE_FALSE(before.empty());
    REQUIRE_FALSE(FileUtil::CreateTarArchive(HostPath(archive), files));
    REQUIRE(ReadHostFile(archive) == before);
    REQUIRE(FileUtil::ExtractTarArchive(HostPath(archive), HostPath(extracted)));
    REQUIRE(ReadHostFile(extracted / "game.cci") == payload);
    REQUIRE(ReadHostFile(extracted / "update.cia") == payload);
    REQUIRE_FALSE(FileUtil::ExtractTarArchive(HostPath(archive), HostPath(extracted)));
    REQUIRE(ReadHostFile(extracted / "game.cci") == payload);

    const auto cancel = [](u64 copied, u64) { return copied == 0; };
    const auto cancelled = temp.path / "cancelled.tar";
    REQUIRE_FALSE(FileUtil::CreateTarArchive(HostPath(cancelled), files, cancel));
    REQUIRE_FALSE(fs::exists(cancelled));
    const auto cancelled_dir = temp.path / "cancelled";
    REQUIRE_FALSE(FileUtil::ExtractTarArchive(HostPath(archive), HostPath(cancelled_dir), cancel));
    REQUIRE_FALSE(fs::exists(cancelled_dir));
}


TEST_CASE("CIA installation bundle shape accepts only nonempty CIA members",
          "[common][tar]") {
    REQUIRE(IsCIAInstallBundle(std::vector<Member>{{"base.cia", 512, 1},
                                                   {"update.ZCIA", 1536, 1},
                                                   {"dlc.cia", 2560, 1},
                                                   {"metadata", 3584, 0}}));
    REQUIRE(IsCIAInstallBundle(std::vector<Member>{{"update.cia", 512, 1}}));
    REQUIRE_FALSE(IsCIAInstallBundle(std::vector<Member>{{"metadata", 512, 1}}));
    REQUIRE_FALSE(IsCIAInstallBundle(std::vector<Member>{{"base.cia", 512, 0}}));
    REQUIRE_FALSE(IsCIAInstallBundle(std::vector<Member>{{"game.cci", 512, 1},
                                                         {"update.cia", 1536, 1}}));
    REQUIRE_FALSE(IsCIAInstallBundle(std::vector<Member>{{"nested.bcia", 512, 1}}));
}


TEST_CASE("Bundle creation classification chooses exactly one outer format", "[common][tar]") {
    REQUIRE(ClassifyBundle(std::vector<Member>{{"game.3ds", 0, 1},
                                               {"content-1.zcia", 0, 1}}) == BundleKind::NCSD);
    REQUIRE(ClassifyBundle(std::vector<Member>{{"game.zcxi", 0, 1}}) == BundleKind::NCCH);
    REQUIRE(ClassifyBundle(std::vector<Member>{{"content-1.cia", 0, 1},
                                               {"content-2.zcia", 0, 1}}) == BundleKind::CIA);
    REQUIRE_FALSE(ClassifyBundle(std::vector<Member>{{"game.cci", 0, 1},
                                                      {"other.cxi", 0, 1}}));
    REQUIRE_FALSE(ClassifyBundle(std::vector<Member>{{"nested.bcia", 0, 1}}));
    REQUIRE_FALSE(ClassifyBundle(std::vector<Member>{{"metadata", 0, 1}}));
    REQUIRE_FALSE(ClassifyBundle(std::vector<Member>{{"game.cci", 0, 0}}));
}


TEST_CASE("Z3DS layout bounds metadata and compressed data", "[common][tar][z3ds]") {
    FileUtil::Z3DSFileHeader h{};
    h.header_size = sizeof(h);
    h.metadata_size = 16;
    h.compressed_size = 100;
    h.uncompressed_size = 200;
    REQUIRE(FileUtil::ValidateZ3DSLayout(h, 148));
    REQUIRE_FALSE(FileUtil::ValidateZ3DSLayout(h, 147));
    REQUIRE_FALSE(FileUtil::ValidateZ3DSLayout(h, 149));
    h.metadata_size = 0xFFFFFFFF;
    REQUIRE_FALSE(FileUtil::ValidateZ3DSLayout(h, 148));
    h.metadata_size = 16;
    h.uncompressed_size = 0x8000000000000000ULL;
    REQUIRE_FALSE(FileUtil::ValidateZ3DSLayout(h, 148));
}

TEST_CASE("CST bundle marker requires matching identity", "[core][savestate][tar]") {
    std::array<u8, 168> reserved{};
    Core::BundleStateDigest digest{};
    digest[0] = 42;
    REQUIRE(Core::MatchesBundleState(reserved, false, std::nullopt));
    REQUIRE_FALSE(Core::MatchesBundleState(reserved, true, digest));
    std::copy(Core::BundleStateMarker.begin(), Core::BundleStateMarker.end(), reserved.begin());
    std::copy(digest.begin(), digest.end(), reserved.begin() + Core::BundleStateMarker.size());
    REQUIRE(Core::MatchesBundleState(reserved, true, digest));
    REQUIRE_FALSE(Core::MatchesBundleState(reserved, false, std::nullopt));
    REQUIRE_FALSE(Core::MatchesBundleState(reserved, true, std::nullopt));
    digest[0]++;
    REQUIRE_FALSE(Core::MatchesBundleState(reserved, true, digest));
}


TEST_CASE("Z3DS member roundtrip preserves bounds and survives explicit close", "[common][tar][z3ds]") {
    TempTarDirectory temp;
    REQUIRE_FALSE(temp.path.empty());
    const auto compressed = temp.path / "game.zcxi";
    const auto archive_path = temp.path / "game.bcxi";
    std::vector<u8> original(128 * 1024);
    for (std::size_t i = 0; i < original.size(); ++i) {
        original[i] = static_cast<u8>(i % 251);
    }
    {
        auto file = std::make_unique<FileUtil::IOFile>(HostPath(compressed), "wb");
        REQUIRE(file->IsOpen());
        FileUtil::Z3DSWriteIOFile writer(std::move(file), {'N', 'C', 'C', 'H'}, 64 * 1024);
        REQUIRE(writer.WriteBytes(original.data(), original.size()) == original.size());
        REQUIRE(writer.Close());
        REQUIRE(writer.Close());
    }
    const std::vector<FileUtil::TarSource> sources{{"game.zcxi", HostPath(compressed)}};
    REQUIRE(FileUtil::CreateTarArchive(HostPath(archive_path), sources));
    auto archive = FileUtil::TarArchive::OpenTarArchive(HostPath(archive_path));
    REQUIRE(archive);
    auto member = archive->OpenSubFile("game.zcxi");
    REQUIRE(member->IsOpen());
    FileUtil::Z3DSReadIOFile reader(std::move(member));
    REQUIRE(reader.IsGood());
    REQUIRE(reader.GetSize() == original.size());
    std::vector<u8> actual(original.size());
    REQUIRE(reader.ReadAtBytes(actual.data(), actual.size(), 0) == actual.size());
    REQUIRE(actual == original);
    REQUIRE(reader.ReadAtBytes(actual.data(), 16, original.size() - 4) == 4);
    REQUIRE(reader.ReadAtBytes(actual.data(), 16, original.size()) == 0);
    auto copy = reader.OpenCopy();
    REQUIRE(copy->IsGood());
    REQUIRE(copy->ReadAtBytes(actual.data(), 16, 65530) == 16);
    REQUIRE(std::equal(actual.begin(), actual.begin() + 16, original.begin() + 65530));
}

TEST_CASE("NCSD bundle partitions cannot wrap or escape the ROM member", "[core][tar]") {
    TempTarDirectory temp;
    REQUIRE_FALSE(temp.path.empty());
    const auto rom = temp.path / "game.cci";
    NCSD_Header header{};
    header.magic = FileUtil::MakeMagic('N', 'C', 'S', 'D');
    header.partitions[0].offset = 0x800000;
    header.partitions[0].size = 1;
    {
        std::ofstream file(rom, std::ios::binary);
        file.write(reinterpret_cast<const char*>(&header), sizeof(header));
        REQUIRE(file.good());
    }
    const auto path = temp.path / "game.bcci";
    const std::vector<FileUtil::TarSource> files{{"game.cci", HostPath(rom)}};
    REQUIRE(FileUtil::CreateTarArchive(HostPath(path), files));
    FileSys::NCCHContainer container(HostPath(path));
    REQUIRE(container.LoadHeader() != Loader::ResultStatus::Success);
}

TEST_CASE("Bounded TAR member rejects overflowing relative seeks", "[common][tar]") {
    TempTarDirectory temp;
    REQUIRE_FALSE(temp.path.empty());
    const auto source = temp.path / "source.bin";
    {
        std::ofstream file(source, std::ios::binary);
        file << "0123456789";
    }
    const auto path = temp.path / "test.tar";
    const std::vector<FileUtil::TarSource> files{{"game.cci", HostPath(source)}};
    REQUIRE(FileUtil::CreateTarArchive(HostPath(path), files));
    auto archive = FileUtil::TarArchive::OpenTarArchive(HostPath(path));
    REQUIRE(archive);
    auto member = archive->OpenSubFile("game.cci");
    REQUIRE(member->Seek(1, SEEK_SET));
    REQUIRE_FALSE(member->Seek(std::numeric_limits<s64>::max(), SEEK_CUR));
    auto second = archive->OpenSubFile("game.cci");
    REQUIRE_FALSE(second->Seek(std::numeric_limits<s64>::min(), SEEK_END));
}
