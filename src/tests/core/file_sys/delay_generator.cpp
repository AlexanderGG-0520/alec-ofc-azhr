// Copyright 2026 Azahar Emulator Project contributors
// Licensed under GPLv2 or any later version.

#include <memory>
#include <catch2/catch_test_macros.hpp>
#include "common/file_util.h"
#include "core/file_sys/archive_nand.h"
#include "core/file_sys/disk_archive.h"
#include "core/file_sys/savedata_archive.h"

namespace FileSys {
namespace {

class InspectSaveDataArchive : public SaveDataArchive {
public:
    using SaveDataArchive::SaveDataArchive;

    bool HasGenerator() const {
        return static_cast<bool>(delay_generator);
    }
};

class InspectNANDArchive : public NANDArchive {
public:
    using NANDArchive::NANDArchive;

    bool HasGenerator() const {
        return static_cast<bool>(delay_generator);
    }
};

class InspectDiskFile : public DiskFile {
public:
    using DiskFile::DiskFile;

    bool HasGenerator() const {
        return static_cast<bool>(delay_generator);
    }
};

class TestDelayGenerator : public DelayGenerator {
public:
    u64 GetReadDelayNs(std::size_t length) override {
        return 123 + length;
    }
    u64 GetOpenDelayNs() override {
        return 456;
    }
};

TEST_CASE("FS archives initialize a default delay generator before first I/O", "[fs][delay]") {
    DefaultDelayGenerator expected;
    InspectSaveDataArchive save("unused");
    InspectNANDArchive nand("unused", NANDArchiveType::RW);
    REQUIRE(save.HasGenerator());
    REQUIRE(nand.HasGenerator());
    CHECK(save.GetOpenDelayNs() == expected.GetOpenDelayNs());
    CHECK(nand.GetOpenDelayNs() == expected.GetOpenDelayNs());
}

TEST_CASE("FS DiskFile preserves default and explicit delay generators", "[fs][delay]") {
    DefaultDelayGenerator expected;
    InspectDiskFile fallback(FileUtil::IOFile{}, Mode::ReadOnly(), nullptr);
    REQUIRE(fallback.HasGenerator());
    CHECK(fallback.GetOpenDelayNs() == expected.GetOpenDelayNs());
    CHECK(fallback.GetReadDelayNs(4096) == expected.GetReadDelayNs(4096));

    InspectDiskFile explicit_model(FileUtil::IOFile{}, Mode::ReadOnly(),
                                   std::make_unique<TestDelayGenerator>());
    REQUIRE(explicit_model.HasGenerator());
    CHECK(explicit_model.GetOpenDelayNs() == 456);
    CHECK(explicit_model.GetReadDelayNs(4096) == 4219);
}

} // namespace
} // namespace FileSys
