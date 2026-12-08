// Copyright 2026 Azahar YW contributors
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.
#pragma once

#include <algorithm>
#include <mutex>
#include "common/common_types.h"

namespace VideoCore {

struct SurfaceCacheCounters {
    u64 new_surfaces{};
    u64 recycled_surfaces{};
    u64 custom_replacements{};
    u64 sentenced_surfaces{};
    u64 gc_erased_surfaces{};
    u64 pending_surfaces{};
    u64 peak_pending_surfaces{};
    u64 gc_passes{};
    u64 gc_retained_in_use{};
    u64 gc_retained_young{};
    u64 match_hits{};
    u64 match_misses{};

    void UpdatePending(u64 count) {
        pending_surfaces = count;
        peak_pending_surfaces = std::max(peak_pending_surfaces, count);
    }
};

// Stable host-side publication channel, independent of renderer lifetime.
// Only snapshots cross threads; the cache owns the working counters.
class SurfaceCacheTelemetry {
public:
    struct Snapshot {
        u64 generation{};
        u64 frame{};
        bool available{};
        SurfaceCacheCounters counters{};
    };

    u64 Begin() {
        std::scoped_lock lock{mutex};
        const u64 next = sample.generation + 1;
        sample = {};
        sample.generation = next;
        return next;
    }

    void Publish(u64 generation, u64 frame, const SurfaceCacheCounters& counters) {
        std::scoped_lock lock{mutex};
        if (generation != sample.generation) {
            return;
        }
        sample = {generation, frame, true, counters};
    }

    Snapshot Read() const {
        std::scoped_lock lock{mutex};
        return sample;
    }

private:
    mutable std::mutex mutex;
    Snapshot sample{};
};

} // namespace VideoCore
