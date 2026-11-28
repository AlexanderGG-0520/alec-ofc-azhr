// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

#include <array>
#include <limits>
#include <vector>
#include <cryptopp/sha.h>
#include <utility>
#include "common/file_derived.h"
#include "common/logging/log.h"
#include "common/tar_file.h"
#include "core/hle/service/am/am.h"
#include "core/hle/service/am/bundle_cia_handler.h"
#include "core/hle/service/am/trust_chain.h"
#include "core/hle/service/fs/archive.h"
#include "core/loader/loader.h"

namespace Service::AM {

bool IsBootBundleUpdateRequest(u64 selected_title, u64 requested_title,
                               FS::MediaType media_type, u32 content_index) {
    return IsBundleUpdate(selected_title) && selected_title == requested_title &&
           media_type == FS::MediaType::SDMC && content_index == 0;
}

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
    bool has_dlc = false;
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
        if (IsBundleDLC(title_id)) {
            if (has_dlc) {
                LOG_ERROR(Service_AM, "Multiple bundled DLC groups are not supported yet");
                return false;
            }
            has_dlc = true;
        }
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

namespace {
bool VerifyBundleMetadata(FileSys::CIAContainer& container) {
    auto& ticket = container.GetTicket();
    return ticket.GetConsoleID() == 0 && VerifyTicket(ticket).IsSuccess() &&
           VerifyTitleMetadata(container.GetTitleMetadata()).IsSuccess();
}
} // namespace

std::unique_ptr<FileUtil::IOFileBase> BundleCIAHandler::OpenVerifiedUpdate(u64 title_id) {
    if (!IsBundleUpdate(title_id)) {
        return std::make_unique<FileUtil::NullIOFile>();
    }
    return OpenVerifiedContent(title_id, 0);
}

bool BundleCIAHandler::HasVerifiedUpdateRights(u64 title_id, u32 index) {
    if (!IsBundleUpdate(title_id) || index != 0) {
        return false;
    }
    const auto it = containers.find(title_id);
    if (it == containers.end()) {
        return false;
    }
    auto& container = it->second;
    return container.HasBundleContent(0) && VerifyBundleMetadata(container) &&
           container.GetTicket().HasRights(0);
}

std::optional<std::vector<BundleDLCContentInfo>> BundleCIAHandler::GetVerifiedDLCContents(
    u64 title_id) {
    const auto it = containers.find(title_id);
    if (!IsBundleDLC(title_id) || it == containers.end() || !VerifyBundleMetadata(it->second)) {
        return std::nullopt;
    }
    auto& container = it->second;
    auto& ticket = container.GetTicket();
    const auto& tmd = container.GetTitleMetadata();
    std::vector<BundleDLCContentInfo> result;
    result.reserve(tmd.GetContentCount());
    for (std::size_t pos = 0; pos < tmd.GetContentCount(); ++pos) {
        const u16 index = tmd.GetContentIndexByPosition(pos);
        result.push_back({index, tmd.GetContentTypeByIndex(pos), tmd.GetContentIDByIndex(pos),
                          tmd.GetContentSizeByIndex(pos), ticket.HasRights(index),
                          container.HasBundleContent(index)});
    }
    return result;
}

std::unique_ptr<FileUtil::IOFileBase> BundleCIAHandler::OpenVerifiedDLC(u64 title_id, u32 index) {
    if (!CanOpenBundleDLC(title_id, title_id, index)) {
        return std::make_unique<FileUtil::NullIOFile>();
    }
    return OpenVerifiedContent(title_id, static_cast<u16>(index));
}

std::unique_ptr<FileUtil::IOFileBase> BundleCIAHandler::OpenVerifiedContent(u64 title_id,
                                                                         u16 index) {
    const auto fail = [] { return std::make_unique<FileUtil::NullIOFile>(); };
    const auto it = containers.find(title_id);
    if (it == containers.end()) {
        return fail();
    }
    auto& container = it->second;
    auto& ticket = container.GetTicket();
    const auto& tmd = container.GetTitleMetadata();
    if (!VerifyBundleMetadata(container) || !ticket.HasRights(index)) {
        LOG_ERROR(Service_AM, "Bundled content metadata or rights verification failed");
        return fail();
    }
    // TMD accessors are positional; the requested index may be absent in a sparse table.
    for (std::size_t i = 0; i < tmd.GetContentCount(); ++i) {
        if (tmd.GetContentIndexByPosition(i) != index) {
            continue;
        }
        auto file = container.OpenBundleContent(index);
        constexpr u64 max_content_size = 0xFFFFFFFFULL;
        const u64 size = tmd.GetContentSizeByIndex(i);
        if (!file->IsOpen() || !file->IsGood() || size == 0 || size > max_content_size ||
            file->GetSize() != size) {
            return fail();
        }
        // Use bounded streaming reads; no whole-content allocation.
        CryptoPP::SHA256 hash;
        std::vector<u8> buffer(64 * 1024);
        u64 offset = 0;
        while (offset < size) {
            const auto count = static_cast<std::size_t>(std::min<u64>(buffer.size(), size - offset));
            if (file->ReadAtBytes(buffer.data(), count, static_cast<std::size_t>(offset)) != count) {
                return fail();
            }
            hash.Update(buffer.data(), count);
            offset += count;
        }
        std::array<u8, CryptoPP::SHA256::DIGESTSIZE> digest{};
        hash.Final(digest.data());
        if (digest != tmd.GetContentHashByIndex(i) || !file->Seek(0, SEEK_SET)) {
            LOG_ERROR(Service_AM, "Bundled content hash mismatch");
            return fail();
        }
        return file;
    }
    return fail();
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
