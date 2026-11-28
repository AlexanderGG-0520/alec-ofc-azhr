// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

#pragma once

#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>
#include <boost/serialization/base_object.hpp>
#include <boost/serialization/export.hpp>
#include "common/file_derived.h"
#include "common/tar_header.h"

namespace FileUtil {

class TarIOFile final : public SubIOFile {
public:
    using SubIOFile::SubIOFile;

    TarIOFile() = default;
    std::unique_ptr<IOFileBase> OpenCopy() const override;
    bool Resize(u64) override {
        return false;
    }

protected:
    std::size_t WriteImpl(const void*, std::size_t, std::size_t) override {
        return 0;
    }
    IOType::Type MyType() const override {
        return IOType::Type::TarIOFile;
    }

private:
    template <class Archive>
    void serialize(Archive& ar, const unsigned int) {
        // Serialize the actual fragment offset/capacity, not just IOFileBase.
        ar& boost::serialization::base_object<SubIOFile>(*this);
    }
    friend class boost::serialization::access;
};

struct TarSource {
    std::string name; // Explicit portable member name, not the host path.
    std::string path; // Local source file.
};

// Optional callback returns false to cancel after a bounded copy chunk.
using TarProgress = std::function<bool(u64 written, u64 total)>;

// Create a regular TAR with no overwrite. Only local filesystem paths are
// supported. Removes the newly created output if an operation fails/cancels.
bool CreateTarArchive(const std::string& destination, std::span<const TarSource> sources,
                      const TarProgress& progress = {});

// Extract validated visible regular members into a NEW directory. The parent
// directory must exist. No merging, overwrite, links or special files.
bool ExtractTarArchive(const std::string& source, const std::string& new_directory,
                       const TarProgress& progress = {});

class TarArchive {
public:
    using TarFileInfo = TarDetail::Member;

    TarArchive() = default;
    explicit TarArchive(const std::string& filename);
    explicit TarArchive(std::unique_ptr<IOFileBase>&& file);

    static std::unique_ptr<TarArchive> OpenTarArchive(const std::string& filename);
    static std::unique_ptr<TarArchive> OpenTarArchive(std::unique_ptr<IOFileBase>&& file);

    bool IsGood() const {
        return good;
    }

    const std::vector<TarFileInfo>& GetFileList() const {
        return files;
    }

    std::unique_ptr<IOFileBase> OpenSubFile(const TarFileInfo& info);
    std::unique_ptr<IOFileBase> OpenSubFile(const std::string& filename);

private:
    std::unique_ptr<IOFileBase> file;
    std::vector<TarFileInfo> files;
    bool good = false;
};

} // namespace FileUtil

BOOST_CLASS_EXPORT_KEY(FileUtil::TarIOFile)
