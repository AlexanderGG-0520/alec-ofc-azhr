// Copyright 2025-2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

#include <array>
#include <charconv>
#include <optional>
#include <string_view>
#include <string>
#include <fmt/format.h>
#include <QCryptographicHash>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QTimer>
#include <QRegularExpression>
#include <QSysInfo>
#include <json.hpp>
#include "common/logging/log.h"
#include "common/scm_rev.h"
#include "update_checker.h"

namespace {
constexpr auto repository_path = "/AlexanderGG-0520/alec-ofc-azhr/releases/download/";
constexpr qint64 max_asset_size = 2LL * 1024 * 1024 * 1024;

bool AllowedDownloadHost(const QUrl& url) {
    return url.isValid() && url.scheme() == QStringLiteral("https") &&
           url.userInfo().isEmpty() && (url.port() == -1 || url.port() == 443) &&
           (url.host() == QStringLiteral("github.com") ||
            url.host() == QStringLiteral("release-assets.githubusercontent.com") ||
            url.host() == QStringLiteral("objects.githubusercontent.com"));
}

// A worker-local manager uses Qt's platform TLS backend and trust store.
// Redirects are followed explicitly, only to known HTTPS asset hosts.
bool Fetch(const QUrl& initial, bool allow_redirects,
           const std::function<bool(const QByteArray&)>& receive,
           const std::function<bool()>& active) {
    QNetworkAccessManager manager;
    QUrl url = initial;
    for (int redirect = 0; redirect <= 5; ++redirect) {
        if (!active()) return false;
        QNetworkRequest request(url);
        request.setRawHeader("User-Agent", "Azahar-YW-Updater");
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                             QNetworkRequest::ManualRedirectPolicy);
        request.setTransferTimeout(30000);
        auto* reply = manager.get(request);
        reply->setReadBufferSize(256 * 1024);
        QEventLoop loop;
        QTimer poll;
        poll.setInterval(100);
        bool valid = true;
        const auto drain = [&] {
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            while (reply->bytesAvailable() > 0) {
                const auto bytes = reply->read(64 * 1024);
                if (bytes.isEmpty()) break;
                if (status == 200 && (!active() || !receive(bytes))) {
                    valid = false;
                    reply->abort();
                    break;
                }
            }
        };
        QObject::connect(reply, &QNetworkReply::readyRead, &loop, drain);
        QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
            if (!active()) {
                valid = false;
                reply->abort();
            }
        });
        poll.start();
        if (!reply->isFinished()) loop.exec();
        drain();
        poll.stop();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto location = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
        const bool success = valid && reply->error() == QNetworkReply::NoError;
        delete reply;
        if (!success || !active()) return false;
        if (status == 200) return true;
        if (!allow_redirects || status < 300 || status >= 400 || location.isEmpty()) return false;
        url = url.resolved(location);
        if (!AllowedDownloadHost(url)) return false;
    }
    return false;
}

std::optional<std::string> GetResponse(std::string url, std::string path) {
    QByteArray data;
    const bool ok = Fetch(QUrl(QString::fromStdString(url + path)), false,
                          [&](const QByteArray& bytes) {
                              if (data.size() + bytes.size() > 8 * 1024 * 1024) return false;
                              data += bytes;
                              return true;
                          }, [] { return true; });
    if (!ok) return {};
    return data.toStdString();
}
} // namespace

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

std::optional<UpdateChecker::UpdateAsset> UpdateChecker::GetUpdateAsset(
    const QString& tag, InstallKind kind) {
    const auto current = ParseYwVersion(Common::g_build_fullname);
    const auto target = ParseYwVersion(tag.toStdString());
    if (!current || !target || *target <= *current) return {};
    const auto metadata = GetResponse("https://api.github.com",
        "/repos/AlexanderGG-0520/alec-ofc-azhr/releases/tags/" + tag.toStdString());
    if (!metadata) return {};
    try {
        const auto release = nlohmann::json::parse(*metadata);
        if (release.value("draft", true) ||
            release.value("tag_name", std::string{}) != tag.toStdString() ||
            !release.contains("assets") || !release["assets"].is_array()) return {};
        const QString variant = QStringLiteral(AZAHAR_YW_UPDATE_VARIANT);
        QString pattern;
#ifdef _WIN32
        if (variant != QStringLiteral("msvc") && variant != QStringLiteral("msys2") &&
            variant != QStringLiteral("mxe")) return {};
        pattern = QStringLiteral("^azahar-windows-%1-%2%3$")
                      .arg(variant, QRegularExpression::escape(tag),
                           kind == InstallKind::WindowsInstaller
                               ? QStringLiteral("-installer\\.exe")
                               : QStringLiteral("(?:-portable)?\\.zip"));
#elif defined(__APPLE__)
        if (kind != InstallKind::Archive) return {};
        pattern = QStringLiteral("^azahar-macos-universal-%1\\.zip$")
                      .arg(QRegularExpression::escape(tag));
#else
        if (kind != InstallKind::AppImage ||
            (variant != QStringLiteral("appimage") &&
             variant != QStringLiteral("appimage-wayland"))) return {};
        const QString suffix = variant == QStringLiteral("appimage-wayland")
                                   ? QStringLiteral("-wayland") : QString{};
        pattern = QStringLiteral("^azahar%1(?:-%2)?\\.AppImage$")
                      .arg(suffix, QRegularExpression::escape(tag));
#endif
        const QRegularExpression filename(pattern, QRegularExpression::CaseInsensitiveOption);
        const QRegularExpression digest_pattern(QStringLiteral("^sha256:[0-9a-fA-F]{64}$"));
        std::optional<UpdateAsset> selected;
        for (const auto& asset : release["assets"]) {
            const QString name = QString::fromStdString(asset.value("name", std::string{}));
            if (!filename.match(name).hasMatch()) continue;
            if (selected) return {}; // Ambiguous: never guess a binary.
            const QString digest = QString::fromStdString(asset.value("digest", std::string{}));
            const auto size = asset.value("size", qint64{0});
            const QUrl url(QString::fromStdString(asset.value("browser_download_url", std::string{})));
            const QString expected_path = QString::fromLatin1(repository_path) + tag + '/' + name;
            if (!digest_pattern.match(digest).hasMatch() || size <= 0 || size > max_asset_size ||
                !AllowedDownloadHost(url) || url.host() != QStringLiteral("github.com") ||
                url.path() != expected_path || url.hasQuery() || url.hasFragment()) return {};
            selected = UpdateAsset{name, url, QByteArray::fromHex(digest.mid(7).toLatin1()),
                                   size, kind};
        }
        return selected;
    } catch (const nlohmann::json::exception& e) {
        LOG_ERROR(Frontend, "Invalid update asset metadata: {}", e.what());
        return {};
    }
}

bool UpdateChecker::DownloadUpdate(const UpdateAsset& asset, const QString& destination,
                                   const std::function<bool(qint64, qint64)>& progress) {
    const QFileInfo info(destination);
    if (info.exists() || info.isSymLink() || asset.size <= 0 ||
        asset.size > max_asset_size || asset.sha256.size() != 32 ||
        !AllowedDownloadHost(asset.url)) return false;
    QSaveFile file(destination);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly)) return false;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    qint64 written = 0;
    const bool ok = Fetch(asset.url, true, [&](const QByteArray& bytes) {
        if (bytes.size() > asset.size - written || file.write(bytes) != bytes.size()) return false;
        hash.addData(bytes);
        written += bytes.size();
        return progress(written, asset.size);
    }, [&] { return progress(written, asset.size); });
    if (!ok || written != asset.size || hash.result() != asset.sha256 ||
        QFileInfo::exists(destination) || QFileInfo(destination).isSymLink()) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

bool UpdateChecker::InstallAppImage(const QString& verified_file, const QString& appimage,
                                    const std::function<bool(qint64, qint64)>& progress) {
#ifdef __linux__
    // Linux keeps the old inode alive while the AppImage is mounted. Replace
    // only its directory entry, never overwrite a running executable in place.
    const QFileInfo old(appimage);
    if (!old.isFile() || old.isSymLink() || old.canonicalFilePath() != old.absoluteFilePath() ||
        !old.isExecutable() || !old.isWritable()) return false;
    QFile input(verified_file);
    if (!input.open(QIODevice::ReadOnly) || input.size() <= 0) return false;
    const auto magic = input.peek(12);
    if (magic.size() != 12 || magic.left(4) != QByteArray("\x7f" "ELF", 4) ||
        magic.mid(8, 3) != QByteArray("AI\x02", 3)) return false;
    const QString backup = appimage + QStringLiteral(".previous");
    if (QFileInfo::exists(backup) || QFileInfo(backup).isSymLink() ||
        !QFile::copy(appimage, backup)) return false;
    QSaveFile output(appimage);
    output.setDirectWriteFallback(false);
    if (!output.open(QIODevice::WriteOnly) || !output.setPermissions(old.permissions())) {
        return false;
    }
    qint64 written = 0;
    while (!input.atEnd()) {
        const auto bytes = input.read(256 * 1024);
        if (bytes.isEmpty() || output.write(bytes) != bytes.size()) return false;
        written += bytes.size();
        if (!progress(written, input.size())) return false;
    }
    return written == input.size() && output.commit();
#else
    return false;
#endif
}
