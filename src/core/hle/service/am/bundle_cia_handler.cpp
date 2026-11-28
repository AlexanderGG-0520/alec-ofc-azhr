// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

#include <limits>
#include <utility>
#include "common/file_derived.h"
#include "common/logging/log.h"
#include "common/tar_file.h"
#include "core/hle/service/am/am.h"
#include "core/hle/service/am/bundle_cia_handler.h"
#include "core/hle/service/fs/archive.h"
#include "core/loader/loader.h"

namespace Service::AM {

bool BundleCIAHandler::RegisterBundle(const std::string& filename, u64 base_title_id) {
    Clear();
    if ((base_title_id >> 32) != 0x00040000) {
        return false;
    }
    auto archive = FileUtil::TarArchive::OpenTarArchive(filename);
    if (!archive) {
        return false;
    }

    std::map<u64, FileSys::CIAContainer> pending;
    std::size_t main_count = 0;
    for (const auto& member : archive->GetFileList()) {
        if (member.name == "metadata") {
            continue;
        }
        std::string name = member.name;
        for (char& c : name) {
            if (c >= 'A' && c <= 'Z') {
                c = static_cast<char>(c + ('a' - 'A'));
            }
        }
        const bool compressed = name.ends_with(".zcia");
        if (!compressed && !name.ends_with(".cia")) {
            // Reuse stage 2's main-ROM policy without enabling dependency boot yet.
            if (!FileUtil::TarDetail::SelectStandaloneRom(
                    std::span<const FileUtil::TarArchive::TarFileInfo>(&member, 1)) ||
                ++main_count != 1) {
                return false;
            }
            continue;
        }

        FileSys::CIAContainer container;
        const auto result = container.LoadBundleMember(archive->OpenSubFile(member), compressed);
        if (result != Loader::ResultStatus::Success) {
            LOG_ERROR(Service_AM, "Invalid bundled CIA member {}", member.name);
            return false;
        }
        const u64 title_id = container.GetTitleMetadata().GetTitleID();
        if (!IsBundleDependency(base_title_id, title_id) ||
            GetTitleMediaType(title_id) != FS::MediaType::SDMC ||
            ((title_id >> 32) == 0x0004000E && !container.HasBundleContent(0)) ||
            !pending.try_emplace(title_id, std::move(container)).second) {
            LOG_ERROR(Service_AM, "Invalid or duplicate bundled dependency {:016X}", title_id);
            return false;
        }
    }
    if (main_count != 1) {
        return false;
    }
    containers = std::move(pending);
    return true;
}

void BundleCIAHandler::Clear() {
    containers.clear();
}

std::vector<u64> BundleCIAHandler::List() const {
    std::vector<u64> titles;
    titles.reserve(containers.size());
    for (const auto& entry : containers) {
        titles.push_back(entry.first);
    }
    return titles;
}

const FileSys::CIAContainer* BundleCIAHandler::Find(u64 title_id,
                                                   FS::MediaType media_type) const {
    if (media_type != FS::MediaType::SDMC) {
        return nullptr;
    }
    const auto it = containers.find(title_id);
    return it != containers.end() ? &it->second : nullptr;
}

bool BundleCIAHandler::HasTitle(u64 title_id, FS::MediaType media_type) const {
    return Find(title_id, media_type) != nullptr;
}

bool BundleCIAHandler::HasContent(u64 title_id, FS::MediaType media_type,
                                 u64 content_index) const {
    const auto* container = Find(title_id, media_type);
    return container && content_index <= std::numeric_limits<u16>::max() &&
           container->HasBundleContent(static_cast<u16>(content_index));
}

const FileSys::TitleMetadata* BundleCIAHandler::GetTitleMetadata(
    u64 title_id, FS::MediaType media_type) const {
    const auto* container = Find(title_id, media_type);
    return container ? &container->GetTitleMetadata() : nullptr;
}

std::unique_ptr<FileUtil::IOFileBase> BundleCIAHandler::OpenContentFile(
    u64 title_id, FS::MediaType media_type, u64 content_index) const {
    const auto* container = Find(title_id, media_type);
    if (container && content_index <= std::numeric_limits<u16>::max()) {
        return container->OpenBundleContent(static_cast<u16>(content_index));
    }
    return std::make_unique<FileUtil::NullIOFile>();
}

} // namespace Service::AM
