// Copyright 2015-2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

#include <cstdlib>
#include <string_view>
#include "common/logging/log.h"
#include "common/settings.h"
#include "core/core.h"
#include "core/frontend/emu_window.h"
#include "core/tracer/recorder.h"
#include "video_core/debug_utils/debug_utils.h"
#include "video_core/renderer_base.h"

namespace VideoCore {

RendererBase::RendererBase(Core::System& system_, Frontend::EmuWindow& window,
                           Frontend::EmuWindow* secondary_window_)
    : system{system_}, render_window{window}, secondary_window{secondary_window_} {
    const char* opt_in = std::getenv("AZAHAR_YW_QA_GPU_STATS");
    surface_telemetry_enabled = opt_in && std::string_view(opt_in) == "1";
    surface_telemetry_generation = system.qa_surface_cache.Begin();
}

RendererBase::~RendererBase() {
    if (!surface_telemetry_enabled) {
        return;
    }
    const auto sample = system.qa_surface_cache.Read();
    if (!sample.available || sample.generation != surface_telemetry_generation) {
        return;
    }
    const auto& c = sample.counters;
    LOG_INFO(Render, "QA_SURFACE_CACHE_V1 generation={} frame={} new_surfaces={} recycled_surfaces={} "
                     "custom_replacements={} sentenced_surfaces={} gc_erased_surfaces={} "
                     "pending_surfaces={} peak_pending_surfaces={} gc_passes={} "
                     "gc_retained_in_use={} gc_retained_young={} match_hits={} match_misses={}",
             sample.generation, sample.frame, c.new_surfaces, c.recycled_surfaces,
             c.custom_replacements, c.sentenced_surfaces, c.gc_erased_surfaces,
             c.pending_surfaces, c.peak_pending_surfaces, c.gc_passes,
             c.gc_retained_in_use, c.gc_retained_young, c.match_hits, c.match_misses);
}

void RendererBase::PublishSurfaceTelemetry(const SurfaceCacheCounters& counters) {
    if (surface_telemetry_enabled) {
        system.qa_surface_cache.Publish(surface_telemetry_generation,
                                        static_cast<u64>(current_frame), counters);
    }
}

u32 RendererBase::GetResolutionScaleFactor() {
    const auto graphics_api = Settings::GetWorkingGraphicsAPI();
    if (graphics_api == Settings::GraphicsAPI::Software) {
        // Software renderer always render at native resolution
        return 1;
    }

    const u32 scale_factor = Settings::values.resolution_factor.GetValue();
    return scale_factor != 0 ? scale_factor
                             : render_window.GetFramebufferLayout().GetScalingRatio();
}

u8 RendererBase::GetSampleCount() const {
    return Settings::GetAntiAliasingSampleCount(Settings::values.antialiasing.GetValue());
}

void RendererBase::UpdateCurrentFramebufferLayout(bool is_portrait_mode) {
    const auto update_layout = [is_portrait_mode](Frontend::EmuWindow& window) {
        const Layout::FramebufferLayout& layout = window.GetFramebufferLayout();
        window.UpdateCurrentFramebufferLayout(layout.width, layout.height, is_portrait_mode);
    };
    update_layout(render_window);
    if (secondary_window != nullptr) {
        update_layout(*secondary_window);
    }
}

void RendererBase::EndFrame() {
    current_frame++;

    system.perf_stats->EndSystemFrame();

    render_window.PollEvents();

    system.frame_limiter.DoFrameLimiting(system.CoreTiming().GetGlobalTimeUs());
    system.perf_stats->BeginSystemFrame();
}

bool RendererBase::IsScreenshotPending() const {
    return settings.screenshot_requested;
}

void RendererBase::RequestScreenshot(void* data, std::function<void(bool)> callback,
                                     const Layout::FramebufferLayout& layout) {
    if (settings.screenshot_requested) {
        LOG_ERROR(Render, "A screenshot is already requested or in progress, ignoring the request");
        return;
    }
    settings.screenshot_bits = data;
    settings.screenshot_complete_callback = callback;
    settings.screenshot_framebuffer_layout = layout;
    settings.screenshot_requested = true;
}
} // namespace VideoCore
