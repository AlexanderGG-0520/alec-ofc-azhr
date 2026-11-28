// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

#pragma once

#include <algorithm>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "common/common_types.h"
#include "common/swap.h"
#include "core/file_sys/cia_container.h"

namespace Service::FS {
enum class MediaType : u32;
}

namespace Service::AM {

// Only application-specific update and DLC titles may enter this catalog.
constexpr bool IsBundleDependency(u64 base_title_id, u64 dependency_title_id) {
    const u64 category = dependency_title_id >> 32;
    // DLC low byte is a group index, not an application variation.
    // https://www.3dbrew.org/wiki/Title_list/DLC
    const u64 mask = category == 0x0004008C ? 0xFFFFFF00ULL : 0xFFFFFFFFULL;
    return (base_title_id >> 32) == 0x00040000 &&
           (category == 0x0004000E || category == 0x0004008C) &&
           (base_title_id & mask) == (dependency_title_id & mask);
}

// Exact selected title, SDMC only, index zero only.
bool IsBootBundleUpdateRequest(u64 selected_title, u64 requested_title,
                               FS::MediaType media_type, u32 content_index);

constexpr bool IsBundleUpdate(u64 title_id) {
    return (title_id >> 32) == 0x0004000E;
}

constexpr bool IsBundleDLC(u64 title_id) {
    return (title_id >> 32) == 0x0004008C;
}

// A retained session must have at least one dependency, and each selected
// title must be of the correct category and belong to the actual base ROM.
constexpr bool IsValidBootBundleSelection(u64 base, u64 update, u64 dlc) {
    return (update || dlc) &&
           (!update || (IsBundleUpdate(update) && IsBundleDependency(base, update))) &&
           (!dlc || (IsBundleDLC(dlc) && IsBundleDependency(base, dlc)));
}

struct BundleDLCContentInfo {
    u16 index;
    u16 type;
    u32 id;
    u64 size;
    bool owned;
    bool present;
};

constexpr bool IsBundleDLCProgramId(u64 dlc, u64 program_id) {
    return IsBundleDLC(dlc) &&
           (dlc == program_id || IsBundleDependency(program_id, dlc));
}

// Installed DLC takes precedence at boot only.
bool HasInstalledBundleDLC(u64 title_id);

constexpr bool CanOpenBundleDLC(u64 selected_title, u64 requested_title, u32 index) {
    return IsBundleDLC(selected_title) && selected_title == requested_title && index <= 0xFFFF;
}

// Merge only already-selected dependency IDs into a temporary guest-facing
// list. Preserve installed ordering and never add zero or unrelated categories.
inline void AppendBootBundleTitle(std::vector<u64_le>& titles, u64 title_id) {
    if ((IsBundleUpdate(title_id) || IsBundleDLC(title_id)) &&
        std::find(titles.begin(), titles.end(), static_cast<u64_le>(title_id)) == titles.end()) {
        titles.push_back(title_id);
    }
}

// Session-local parsed dependency catalog. Registration does NOT confer rights.
// Do not wire these lookups to guest services until authorization is implemented.
class BundleCIAHandler {
public:
    bool RegisterBundle(const std::string& filename, u64 base_title_id);
    void Clear();

    // Boot-only update access. Requires a common signed ticket, signed TMD,
    // content rights, and a matching SHA-256 digest. Never grants DLC rights.
    std::unique_ptr<FileUtil::IOFileBase> OpenVerifiedUpdate(u64 title_id);
    bool HasVerifiedUpdateRights(u64 title_id, u32 index);
    std::optional<std::vector<BundleDLCContentInfo>> GetVerifiedDLCContents(u64 title_id);
    std::unique_ptr<FileUtil::IOFileBase> OpenVerifiedDLC(u64 title_id, u32 index);

    std::vector<u64> List() const;
    bool HasTitle(u64 title_id, FS::MediaType media_type) const;
    bool HasContent(u64 title_id, FS::MediaType media_type, u64 content_index) const;
    // Borrowed pointer; invalidated by Clear/RegisterBundle or destruction.
    const FileSys::TitleMetadata* GetTitleMetadata(u64 title_id,
                                                   FS::MediaType media_type) const;
    std::unique_ptr<FileUtil::IOFileBase> OpenContentFile(u64 title_id, FS::MediaType media_type,
                                                        u64 content_index) const;

private:
    std::unique_ptr<FileUtil::IOFileBase> OpenVerifiedContent(u64 title_id, u16 index);
    const FileSys::CIAContainer* Find(u64 title_id, FS::MediaType media_type) const;
    std::map<u64, FileSys::CIAContainer> containers;
};

} // namespace Service::AM
