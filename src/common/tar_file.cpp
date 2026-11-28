// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

#include <cstdio>
#include <filesystem>
#include <limits>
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

namespace {
namespace fs = std::filesystem;

constexpr u64 MaxTarSize =
    std::min<u64>(std::numeric_limits<std::size_t>::max(), std::numeric_limits<s64>::max());

// Exclusive creation is important: IOFile("wb") may overwrite on Windows.
std::FILE* OpenNewFile(const fs::path& path) {
#ifdef _WIN32
    return _wfopen(path.c_str(), L"wbx");
#else
    return std::fopen(path.c_str(), "wbx");
#endif
}

class NewFile {
public:
    explicit NewFile(const fs::path& path_) : path(path_), file(OpenNewFile(path)) {}
    NewFile(const NewFile&) = delete;
    NewFile& operator=(const NewFile&) = delete;
    ~NewFile() {
        if (file) {
            std::fclose(file);
        }
        if (created && !committed) {
            std::error_code ec;
            fs::remove(path, ec);
        }
    }
    bool IsOpen() const {
        return file != nullptr;
    }
    bool Write(const void* data, std::size_t size) {
        return file && std::fwrite(data, 1, size, file) == size;
    }
    bool Commit() {
        if (!file) {
            return false;
        }
        const bool good = std::fclose(file) == 0;
        file = nullptr;
        committed = good;
        return good;
    }

private:
    fs::path path;
    std::FILE* file;
    bool created = file != nullptr;
    bool committed = false;
};

bool AddSize(u64& total, u64 amount) {
    if (amount > MaxTarSize - total) {
        return false;
    }
    total += amount;
    return true;
}

bool CopyBytes(IOFileBase& source, NewFile& destination, u64 size, u64& copied, u64 total,
               const TarProgress& progress) {
    std::vector<u8> buffer(1024 * 1024);
    for (u64 offset = 0; offset < size;) {
        const auto count = static_cast<std::size_t>(std::min<u64>(size - offset, buffer.size()));
        if (source.ReadAtBytes(buffer.data(), count, static_cast<std::size_t>(offset)) != count ||
            !destination.Write(buffer.data(), count)) {
            return false;
        }
        offset += count;
        copied += count;
        if (progress && !progress(copied, total)) {
            return false;
        }
    }
    return source.IsGood();
}

struct NewDirectory {
    fs::path path;
    std::vector<fs::path> completed;
    bool committed = false;
    ~NewDirectory() {
        if (!committed) {
            std::error_code ec;
            // Do not recursively delete anything: only remove files we created.
            for (const auto& file : completed) {
                fs::remove(file, ec);
            }
            fs::remove(path, ec);
        }
    }
};
} // namespace

bool CreateTarArchive(const std::string& destination, std::span<const TarSource> sources,
                      const TarProgress& progress) {
    if (sources.empty() || sources.size() > TarDetail::MaxFiles || destination.empty()) {
        return false;
    }
    std::vector<TarDetail::Member> members;
    std::vector<IOFile> inputs;
    members.reserve(sources.size());
    inputs.reserve(sources.size());
    u64 archive_size = 2 * TarDetail::BlockSize;
    u64 total = 0;
    for (const auto& source : sources) {
        std::error_code ec;
        if (!TarDetail::PortableNameKey(source.name) ||
            !fs::is_regular_file(fs::u8path(source.path), ec) || ec) {
            return false;
        }
        auto& file = inputs.emplace_back(source.path, "rb");
        if (!file.IsOpen() || !file.IsGood()) {
            return false;
        }
        const u64 size = file.GetSize();
        const u64 padding = (TarDetail::BlockSize - size % TarDetail::BlockSize) %
                            TarDetail::BlockSize;
        if (!AddSize(archive_size, TarDetail::BlockSize) || !AddSize(archive_size, size) ||
            !AddSize(archive_size, padding) || !AddSize(total, size)) {
            return false;
        }
        members.push_back({source.name, 0, static_cast<std::size_t>(size)});
    }
    if (!TarDetail::ValidatePortableNames(members) || (progress && !progress(0, total))) {
        return false;
    }
    NewFile output(fs::u8path(destination));
    if (!output.IsOpen()) {
        return false;
    }
    const TarDetail::Block zero{};
    u64 copied = 0;
    for (std::size_t i = 0; i < members.size(); ++i) {
        const auto& member = members[i];
        const auto header = TarDetail::MakeRegularHeader(member.name, member.size);
        const auto padding = (TarDetail::BlockSize - member.size % TarDetail::BlockSize) %
                             TarDetail::BlockSize;
        if (!header || !output.Write(header->data(), header->size()) ||
            !CopyBytes(inputs[i], output, member.size, copied, total, progress) ||
            inputs[i].GetSize() != member.size || !output.Write(zero.data(), padding)) {
            return false;
        }
    }
    return output.Write(zero.data(), zero.size()) && output.Write(zero.data(), zero.size()) &&
           output.Commit();
}

bool ExtractTarArchive(const std::string& source, const std::string& new_directory,
                       const TarProgress& progress) {
    if (new_directory.empty()) {
        return false;
    }
    std::error_code ec;
    if (!fs::is_regular_file(fs::u8path(source), ec) || ec) {
        return false;
    }
    auto archive = TarArchive::OpenTarArchive(source);
    if (!archive || !TarDetail::ValidatePortableNames(archive->GetFileList())) {
        return false;
    }
    u64 total = 0;
    for (const auto& member : archive->GetFileList()) {
        if (!AddSize(total, member.size)) {
            return false;
        }
    }
    if (progress && !progress(0, total)) {
        return false;
    }
    const auto directory = fs::u8path(new_directory);
    if (!fs::create_directory(directory, ec) || ec) {
        return false;
    }
    NewDirectory output{directory, {}, false};
    output.completed.reserve(archive->GetFileList().size());
    u64 copied = 0;
    for (const auto& member : archive->GetFileList()) {
        auto path = directory / fs::u8path(member.name);
        auto input = archive->OpenSubFile(member);
        if (!input || !input->IsOpen() || !input->IsGood() || input->GetSize() != member.size) {
            return false;
        }
        NewFile file(path);
        if (!file.IsOpen() || !CopyBytes(*input, file, member.size, copied, total, progress) ||
            !file.Commit()) {
            return false;
        }
        output.completed.push_back(std::move(path));
    }
    output.committed = true;
    return true;
}

} // namespace FileUtil

SERIALIZE_EXPORT_IMPL(FileUtil::TarIOFile);
