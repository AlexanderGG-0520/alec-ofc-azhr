// Copyright 2026 Azahar YW contributors
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

#include <catch2/catch_test_macros.hpp>
#include "video_core/rasterizer_cache/surface_cache_telemetry.h"

TEST_CASE("Surface telemetry retains peak and isolates renderer generations", "[video][qa]") {
    VideoCore::SurfaceCacheTelemetry channel;
    VideoCore::SurfaceCacheCounters counts;
    REQUIRE_FALSE(channel.Read().available);
    counts.UpdatePending(5);
    counts.UpdatePending(2);
    counts.new_surfaces = 10;
    counts.recycled_surfaces = 4;
    const auto first = channel.Begin();
    REQUIRE_FALSE(channel.Read().available);
    channel.Publish(first, 42, counts);
    const auto sample = channel.Read();
    REQUIRE(sample.available);
    REQUIRE(sample.generation == first);
    REQUIRE(sample.frame == 42);
    REQUIRE(sample.counters.new_surfaces == 10);
    REQUIRE(sample.counters.recycled_surfaces == 4);
    REQUIRE(sample.counters.pending_surfaces == 2);
    REQUIRE(sample.counters.peak_pending_surfaces == 5);
    const auto second = channel.Begin();
    REQUIRE(second != first);
    channel.Publish(first, 99, counts);
    REQUIRE_FALSE(channel.Read().available);
    channel.Publish(second, 0, {});
    REQUIRE(channel.Read().available);
    REQUIRE(channel.Read().counters.new_surfaces == 0);
}
