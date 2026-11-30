// Copyright 2025-2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

#include <array>
#include <charconv>
#include <optional>
#include <string_view>
#include <string>
#include <fmt/format.h>
#include <httplib.h>
#include <json.hpp>
#include "common/logging/log.h"
#include "common/scm_rev.h"
#include "update_checker.h"

static std::optional<std::string> GetResponse(std::string url, std::string path) {
    constexpr std::size_t timeout_seconds = 15;

    std::unique_ptr<httplib::Client> client = std::make_unique<httplib::Client>(url);
    client->set_connection_timeout(timeout_seconds);
    client->set_read_timeout(timeout_seconds);
    client->set_write_timeout(timeout_seconds);

    if (client == nullptr) {
        LOG_ERROR(Frontend, "Invalid URL {}{}", url, path);
        return {};
    }

    httplib::Request request{
        .method = "GET",
        .path = path,
    };

    client->enable_server_certificate_verification(true);
    client->set_follow_location(false);
    const auto result = client->send(request);
    if (!result) {
        LOG_ERROR(Frontend, "GET to {}{} returned null", url, path);
        return {};
    }

    const auto& response = result.value();
    if (response.status != 200) {
        LOG_ERROR(Frontend, "GET to {}{} returned error status code: {}", url, path,
                  response.status);
        return {};
    }
    if (!response.headers.contains("content-type")) {
        LOG_ERROR(Frontend, "GET to {}{} returned no content", url, path);
        return {};
    }

    return response.body;
}

namespace {
using Version = std::array<unsigned, 3>;

std::optional<Version> ParseYwVersion(std::string_view tag) {
    if (!tag.starts_with("yw-v")) return {};
    tag.remove_prefix(4);
    Version version{};
    for (std::size_t i = 0; i < version.size(); ++i) {
        const auto dot = tag.find('.');
        if ((i < 2 && dot == std::string_view::npos) ||
            (i == 2 && dot != std::string_view::npos)) return {};
        const auto part = tag.substr(0, dot);
        if (part.empty()) return {};
        const auto [end, error] = std::from_chars(part.data(), part.data() + part.size(), version[i]);
        if (error != std::errc{} || end != part.data() + part.size()) return {};
        if (i < 2) tag.remove_prefix(dot + 1);
    }
    return version;
}
} // namespace

std::optional<std::string> UpdateChecker::GetLatestRelease(bool include_prereleases) {
    const auto current = ParseYwVersion(Common::g_build_fullname);
    // Development SHA builds must not be treated as version 0.
    if (!current) return {};
    constexpr auto url = "https://api.github.com";
    constexpr auto path = "/repos/AlexanderGG-0520/alec-ofc-azhr/releases?per_page=100";
    const auto response = GetResponse(url, path);
    if (!response) return {};
    try {
        const auto releases = nlohmann::json::parse(*response);
        if (!releases.is_array()) return {};
        for (const auto& release : releases) {
            if (!release.value("draft", true) &&
                release.value("tag_name", std::string{}) == Common::g_build_fullname &&
                release.value("prerelease", false)) {
                include_prereleases = true;
            }
        }
        auto best = *current;
        std::optional<std::string> selected;
        for (const auto& release : releases) {
            if (release.value("draft", true) ||
                (!include_prereleases && release.value("prerelease", false)) ||
                !release.contains("assets") || !release["assets"].is_array() ||
                release["assets"].empty()) continue;
            const auto tag = release.value("tag_name", std::string{});
            const auto version = ParseYwVersion(tag);
            if (version && *version > best) {
                best = *version;
                selected = tag;
            }
        }
        return selected;
    } catch (const nlohmann::json::exception& e) {
        LOG_ERROR(Frontend, "YW release metadata parsing failed: {}", e.what());
        return {};
    }
}
