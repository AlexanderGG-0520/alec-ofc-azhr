// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

#include <limits>
#include <string_view>
#include <catch2/catch_test_macros.hpp>
#include "core/hle/service/am/bundle_cia_handler.h"
#include "core/hle/service/fs/archive.h"
#include "core/loader/loader.h"

using namespace Service::AM;
using Service::FS::MediaType;

TEST_CASE("Bundle dependencies are restricted to the base application", "[core][am][tar]") {
    constexpr u64 base = 0x0004000000123400;
    REQUIRE(IsBundleDependency(base, 0x0004000E00123400));
    REQUIRE(IsBundleDependency(base, 0x0004008C00123400));
    REQUIRE_FALSE(IsBundleDependency(base, 0x0004000E00123500));
    REQUIRE_FALSE(IsBundleDependency(base, 0x0004008C00123500));
    REQUIRE_FALSE(IsBundleDependency(base, base));
    REQUIRE_FALSE(IsBundleDependency(base, 0x0004001000123400));
    REQUIRE_FALSE(IsBundleDependency(0x0004001000123400, 0x0004000E00123400));
}

TEST_CASE("Empty bundle catalog has no titles or readable content", "[core][am][tar]") {
    BundleCIAHandler handler;
    constexpr u64 title = 0x0004000E00123400;
    REQUIRE(handler.List().empty());
    REQUIRE_FALSE(handler.HasTitle(title, MediaType::SDMC));
    REQUIRE_FALSE(handler.HasTitle(title, MediaType::NAND));
    REQUIRE_FALSE(handler.HasContent(title, MediaType::SDMC, 0));
    REQUIRE_FALSE(handler.HasContent(title, MediaType::SDMC, 0x10000));
    REQUIRE_FALSE(handler.HasContent(title, MediaType::SDMC, std::numeric_limits<u64>::max()));
    REQUIRE(handler.GetTitleMetadata(title, MediaType::SDMC) == nullptr);
    const auto missing = handler.OpenContentFile(title, MediaType::SDMC, 0);
    REQUIRE(missing);
    REQUIRE_FALSE(missing->IsOpen());
    REQUIRE_FALSE(handler.RegisterBundle("", 0));
    handler.Clear();
    REQUIRE(handler.List().empty());
}

TEST_CASE("Unloaded CIA has no bundle content", "[core][am][tar]") {
    FileSys::CIAContainer container;
    REQUIRE_FALSE(container.HasBundleContent(0));
    REQUIRE_FALSE(container.HasBundleContent(0xFFFF));
}


TEST_CASE("Verified update access does not expose missing titles or DLC", "[core][am][tar]") {
    BundleCIAHandler handler;
    REQUIRE(IsBundleUpdate(0x0004000E00123400));
    REQUIRE_FALSE(IsBundleUpdate(0x0004008C00123400));
    REQUIRE_FALSE(handler.OpenVerifiedUpdate(0x0004000E00123400)->IsOpen());
    REQUIRE_FALSE(handler.OpenVerifiedUpdate(0x0004008C00123400)->IsOpen());
}

TEST_CASE("Boot bundle service routing is restricted to the selected update", "[core][am][tar]") {
    constexpr u64 update = 0x0004000E00123400;
    REQUIRE(IsBootBundleUpdateRequest(update, update, MediaType::SDMC, 0));
    REQUIRE_FALSE(IsBootBundleUpdateRequest(0, update, MediaType::SDMC, 0));
    REQUIRE_FALSE(IsBootBundleUpdateRequest(update, 0x0004000E00123500, MediaType::SDMC, 0));
    REQUIRE_FALSE(IsBootBundleUpdateRequest(update, update, MediaType::SDMC, 1));
    REQUIRE_FALSE(IsBootBundleUpdateRequest(update, update, MediaType::NAND, 0));
    REQUIRE_FALSE(IsBootBundleUpdateRequest(update, update, MediaType::GameCard, 0));
    REQUIRE_FALSE(IsBootBundleUpdateRequest(0x0004008C00123400, 0x0004008C00123400,
                                           MediaType::SDMC, 0));
}


TEST_CASE("Bundled DLC access is limited to an exact title and 16-bit index", "[core][am][tar]") {
    constexpr u64 dlc = 0x0004008C00123400;
    REQUIRE(IsBundleDLC(dlc));
    REQUIRE_FALSE(IsBundleDLC(0x0004000E00123400));
    REQUIRE(CanOpenBundleDLC(dlc, dlc, 0));
    REQUIRE(CanOpenBundleDLC(dlc, dlc, 0xFFFF));
    REQUIRE_FALSE(CanOpenBundleDLC(dlc, dlc, 0x10000));
    REQUIRE_FALSE(CanOpenBundleDLC(dlc, 0x0004008C00123500, 0));
    REQUIRE_FALSE(CanOpenBundleDLC(0, dlc, 0));
    BundleCIAHandler catalog;
    REQUIRE_FALSE(catalog.GetVerifiedDLCContents(dlc));
    REQUIRE_FALSE(catalog.OpenVerifiedDLC(dlc, 0)->IsOpen());
    REQUIRE_FALSE(catalog.OpenVerifiedDLC(dlc, 0x10000)->IsOpen());
}


TEST_CASE("Retained bundle selection cannot change base title or category", "[core][am][tar]") {
    constexpr u64 base = 0x0004000000123400;
    constexpr u64 update = 0x0004000E00123400;
    constexpr u64 dlc = 0x0004008C00123400;
    REQUIRE(IsValidBootBundleSelection(base, update, dlc));
    REQUIRE(IsValidBootBundleSelection(base, update, 0));
    REQUIRE(IsValidBootBundleSelection(base, 0, dlc));
    REQUIRE_FALSE(IsValidBootBundleSelection(base, 0, 0));
    REQUIRE_FALSE(IsValidBootBundleSelection(base, dlc, update));
    REQUIRE_FALSE(IsValidBootBundleSelection(base, 0x0004000E00123500, dlc));
    REQUIRE_FALSE(IsValidBootBundleSelection(base, update, 0x0004008C00123500));
    REQUIRE_FALSE(IsValidBootBundleSelection(0x0004001000123400, update, dlc));
}


TEST_CASE("Boot bundle enumeration preserves installed ordering and avoids duplicates",
          "[core][am][tar]") {
    constexpr u64 base = 0x0004000000123400;
    constexpr u64 update = 0x0004000E00123400;
    constexpr u64 dlc = 0x0004008C00123400;
    std::vector<u64_le> titles{base, update};
    AppendBootBundleTitle(titles, 0);
    AppendBootBundleTitle(titles, base);
    AppendBootBundleTitle(titles, update);
    AppendBootBundleTitle(titles, dlc);
    AppendBootBundleTitle(titles, dlc);
    REQUIRE(titles.size() == 3);
    REQUIRE(titles[0] == base);
    REQUIRE(titles[1] == update);
    REQUIRE(titles[2] == dlc);
}

TEST_CASE("Absent bundled updates never confer rights", "[core][am][tar]") {
    BundleCIAHandler handler;
    REQUIRE_FALSE(handler.HasVerifiedUpdateRights(0x0004000E00123400, 0));
    REQUIRE_FALSE(handler.HasVerifiedUpdateRights(0x0004000E00123400, 1));
    REQUIRE_FALSE(handler.HasVerifiedUpdateRights(0x0004008C00123400, 0));
}


TEST_CASE("ROM bundle format labels distinguish containers from compression",
          "[core][loader][tar]") {
    using Loader::FileType;
    using Loader::GetFileTypeString;
    REQUIRE(std::string_view(GetFileTypeString(FileType::CCI)) == "NCSD");
    REQUIRE(std::string_view(GetFileTypeString(FileType::CXI, true)) == "NCCH (Z)");
    REQUIRE(std::string_view(GetFileTypeString(FileType::CCI, false, true)) == "NCSD (Bundle)");
    REQUIRE(std::string_view(GetFileTypeString(FileType::CXI, true, true)) == "NCCH (Bundle)");
    REQUIRE(std::string_view(GetFileTypeString(FileType::CIA, false, true)) == "CIA");
}


TEST_CASE("DLC group byte is independent of application variation", "[core][am][tar]") {
    constexpr u64 base = 0x0004000000123400;
    constexpr u64 dlc = 0x0004008C00123402;
    REQUIRE(IsBundleDependency(base, dlc));
    REQUIRE(IsBundleDependency(base, 0x0004008C001234FF));
    REQUIRE_FALSE(IsBundleDependency(base, 0x0004008C00123502));
    REQUIRE_FALSE(IsBundleDependency(base, 0x0004000E00123402));
    REQUIRE(IsBundleDLCProgramId(dlc, base));
    REQUIRE(IsBundleDLCProgramId(dlc, dlc));
    REQUIRE_FALSE(IsBundleDLCProgramId(dlc, 0x0004008C00123400));
    REQUIRE_FALSE(IsBundleDLCProgramId(dlc, 0x0004000000123500));
    REQUIRE(IsValidBootBundleSelection(base, 0, dlc));
}
