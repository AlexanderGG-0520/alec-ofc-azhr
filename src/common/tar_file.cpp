// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

#include <utility>
#include "common/archives.h"
#include "common/tar_file.h"

namespace FileUtil {

std::unique_ptr<IOFileBase> TarIOFile::OpenCopy() const {
    auto copy = std::make_unique<TarIOFile>();
    CopyTo(*copy);
    return copy;
}

TarArchive::TarArchive(const std::string& filename)
    : TarArchive(std::make_unique<IOFile>(filename, "rb")) {}

TarArchive::TarArchive(std::unique_ptr<IOFileBase>&& source) : file(std::move(source)) {
    if (!file || !file->IsOpen() || !file->IsGood()) {
        return;
    }
    auto result = TarDetail::Scan(file->GetSize(), [this](std::size_t pos, TarDetail::Block& block) {
        return file->ReadAtBytes(block.data(), block.size(), pos) == block.size();
    });
    if (result) {
        files = std::move(*result);
        good = true;
    }
}

std::unique_ptr<TarArchive> TarArchive::OpenTarArchive(const std::string& filename) {
    auto result = std::make_unique<TarArchive>(filename);
    return result->IsGood() ? std::move(result) : nullptr;
}

std::unique_ptr<TarArchive> TarArchive::OpenTarArchive(std::unique_ptr<IOFileBase>&& source) {
    auto result = std::make_unique<TarArchive>(std::move(source));
    return result->IsGood() ? std::move(result) : nullptr;
}

std::unique_ptr<IOFileBase> TarArchive::OpenSubFile(const TarFileInfo& info) {
    // Resolve only a validated name; never trust caller-provided offsets.
    return OpenSubFile(info.name);
}

std::unique_ptr<IOFileBase> TarArchive::OpenSubFile(const std::string& filename) {
    if (!good) {
        return std::make_unique<NullIOFile>();
    }
    const auto it = std::ranges::find_if(files, [&filename](const auto& info) {
        return info.name == filename;
    });
    if (it == files.end()) {
        return std::make_unique<NullIOFile>();
    }
    auto child = file->OpenCopy();
    if (!child || !child->IsOpen() || !child->IsGood()) {
        return std::make_unique<NullIOFile>();
    }
    auto result = std::make_unique<TarIOFile>(std::move(child), it->position, it->size);
    if (!result->IsGood()) {
        return std::make_unique<NullIOFile>();
    }
    return result;
}

} // namespace FileUtil

SERIALIZE_EXPORT_IMPL(FileUtil::TarIOFile);
