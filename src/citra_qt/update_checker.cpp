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
#include <QProcess>
#include <QProcessEnvironment>
#include <QUuid>
#include <json.hpp>
#include "common/logging/log.h"
#include "common/scm_rev.h"
#include "common/yw_update_version.h"
#include "update_checker.h"
#include "yw_update_scripts.h"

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

using Common::YwUpdate::ParseYwVersion;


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
        QString expected_name;
#ifdef _WIN32
        if (variant != QStringLiteral("msvc") && variant != QStringLiteral("msys2") &&
            variant != QStringLiteral("mxe")) return {};
        expected_name = QStringLiteral("azahar-%1-windows-%2%3")
                            .arg(tag, variant, kind == InstallKind::WindowsInstaller
                                                   ? QStringLiteral("-installer.exe")
                                                   : QStringLiteral(".zip"));
#elif defined(__APPLE__)
        if (kind != InstallKind::Archive) return {};
        expected_name = QStringLiteral("azahar-%1-macos-universal.zip").arg(tag);
#else
        if (kind != InstallKind::AppImage ||
            (variant != QStringLiteral("appimage") &&
             variant != QStringLiteral("appimage-wayland"))) return {};
        expected_name = QStringLiteral("azahar-%1-linux-%2.AppImage").arg(tag, variant);
#endif
        const QRegularExpression digest_pattern(QStringLiteral("^sha256:[0-9a-fA-F]{64}$"));
        std::optional<UpdateAsset> selected;
        for (const auto& asset : release["assets"]) {
            const QString name = QString::fromStdString(asset.value("name", std::string{}));
            if (name != expected_name) continue;
            if (selected) return {}; // Ambiguous: never guess a binary.
            const QString digest = QString::fromStdString(asset.value("digest", std::string{}));
            const auto size = asset.value("size", qint64{0});
            const QUrl url(QString::fromStdString(asset.value("browser_download_url", std::string{})));
            const QString expected_path = QString::fromLatin1(repository_path) + tag + QLatin1Char('/') + name;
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
    const auto is_appimage = [](QFile& file) {
        const auto magic = file.peek(12);
        return magic.size() == 12 && magic.left(4) == QByteArray("\x7f" "ELF", 4) &&
               magic.mid(8, 3) == QByteArray("AI\x02", 3);
    };
    QFile original(appimage);
    if (!original.open(QIODevice::ReadOnly) || !is_appimage(original)) return false;
    original.close();
    QFile input(verified_file);
    if (!input.open(QIODevice::ReadOnly) || !is_appimage(input)) return false;
    const QString backup = appimage + QStringLiteral(".previous-") +
                           QUuid::createUuid().toString(QUuid::WithoutBraces);
    if (!QFile::copy(appimage, backup)) return false;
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

std::optional<QString> UpdateChecker::ArchiveInstallRoot(const QString& executable,
                                                         const QString& user_directory) {
#if defined(_WIN32) || defined(__APPLE__)
    const QFileInfo exe(executable);
    if (!exe.isFile() || exe.isSymLink() || exe.canonicalFilePath().isEmpty()) return {};
    QDir directory(exe.absolutePath());
#ifdef _WIN32
    if (exe.fileName().compare(QStringLiteral("azahar.exe"), Qt::CaseInsensitive) != 0 ||
        QFileInfo::exists(directory.filePath(QStringLiteral("uninst.exe"))) ||
        directory.isRoot() || !QFileInfo(directory.absolutePath()).isWritable()) return {};
#else
    if (exe.fileName() != QStringLiteral("azahar") || directory.dirName() != QStringLiteral("MacOS") ||
        !directory.cdUp() || directory.dirName() != QStringLiteral("Contents") ||
        !directory.cdUp() ||
        (directory.dirName() != QStringLiteral("Azahar.app") &&
         directory.dirName() != QStringLiteral("azahar.app"))) return {};
    const QFileInfo root(directory.absolutePath());
    if (!root.dir().exists() || !QFileInfo(root.absolutePath()).isWritable()) return {};
    const QString user = QFileInfo(user_directory).canonicalFilePath();
    if (user.isEmpty() || user == root.absoluteFilePath() ||
        user.startsWith(root.absoluteFilePath() + QLatin1Char('/'))) return {};
#endif
    const QFileInfo root_info(directory.absolutePath());
    if (root_info.isSymLink() || root_info.canonicalFilePath() != root_info.absoluteFilePath() ||
        user_directory.isEmpty() || !QFileInfo(user_directory).isDir()) return {};
    return directory.absolutePath();
#else
    return {};
#endif
}

bool UpdateChecker::StartWindowsInstaller(const QString& verified_file, qint64 parent_pid) {
#ifdef _WIN32
    const QFileInfo file(verified_file);
    if (!file.isFile() || file.isSymLink() || parent_pid <= 0) return false;
    const QString powershell = QDir(qEnvironmentVariable("SystemRoot")).filePath(
        QStringLiteral("System32/WindowsPowerShell/v1.0/powershell.exe"));
    if (!QFileInfo(powershell).isFile()) return false;

    // Pass paths as data, not interpolated PowerShell source.
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("AZAHAR_YW_UPDATE_INSTALLER"),
                       QDir::toNativeSeparators(file.absoluteFilePath()));
    environment.insert(QStringLiteral("AZAHAR_YW_UPDATE_PID"), QString::number(parent_pid));
    const auto script = QString::fromUtf8(R"PS(
$ErrorActionPreference = 'Stop'
try {
    $parent = Get-Process -Id ([int]$env:AZAHAR_YW_UPDATE_PID) -ErrorAction SilentlyContinue
    if ($null -ne $parent) {
        try {
            if (-not $parent.WaitForExit(120000)) {
                throw 'Azahar did not exit within 120 seconds.'
            }
        } finally {
            $parent.Dispose()
        }
    }
    Start-Process -FilePath $env:AZAHAR_YW_UPDATE_INSTALLER -ErrorAction Stop
} catch {
    Add-Type -AssemblyName System.Windows.Forms
    [void][System.Windows.Forms.MessageBox]::Show(
        ("Automatic update failed: " + $_.Exception.Message +
         "`nAfter Azahar exits, open the installer manually:`n" + $env:AZAHAR_YW_UPDATE_INSTALLER),
        'Azahar Update')
    exit 1
}
)PS");
    const QByteArray utf16(reinterpret_cast<const char*>(script.utf16()),
                           script.size() * static_cast<qsizetype>(sizeof(char16_t)));
    QProcess helper;
    helper.setProgram(powershell);
    helper.setWorkingDirectory(file.absolutePath());
    helper.setProcessEnvironment(environment);
    helper.setArguments({QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
                         QStringLiteral("-WindowStyle"), QStringLiteral("Hidden"),
                         QStringLiteral("-EncodedCommand"), QString::fromLatin1(utf16.toBase64())});
    return helper.startDetached();
#else
    return false;
#endif
}

bool UpdateChecker::StartArchiveUpdate(const QString& verified_file, const QString& root,
                                       const QString& user_directory, qint64 parent_pid) {
#if defined(_WIN32) || defined(__APPLE__)
    const QFileInfo file(verified_file);
    if (!file.isFile() || file.isSymLink() || parent_pid <= 0 ||
        !QFileInfo(root).isDir()) return false;
    QProcess helper;
    helper.setWorkingDirectory(file.absolutePath());
#ifdef _WIN32
    const QString powershell = QDir(qEnvironmentVariable("SystemRoot")).filePath(
        QStringLiteral("System32/WindowsPowerShell/v1.0/powershell.exe"));
    if (!QFileInfo(powershell).isFile()) return false;
    // No interpolation of paths into code. Supply data through the child environment.
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("AZAHAR_YW_UPDATE_ARCHIVE"),
                       QDir::toNativeSeparators(file.absoluteFilePath()));
    environment.insert(QStringLiteral("AZAHAR_YW_UPDATE_ROOT"), QDir::toNativeSeparators(root));
    const QString canonical_user = QFileInfo(user_directory).canonicalFilePath();
    if (canonical_user.isEmpty()) return false;
    environment.insert(QStringLiteral("AZAHAR_YW_UPDATE_USER"),
                       QDir::toNativeSeparators(canonical_user));
    environment.insert(QStringLiteral("AZAHAR_YW_UPDATE_PID"), QString::number(parent_pid));
    helper.setProcessEnvironment(environment);
    const auto script = QString::fromUtf8(Scripts::windows_portable);
    const QByteArray utf16(reinterpret_cast<const char*>(script.utf16()),
                           script.size() * static_cast<qsizetype>(sizeof(char16_t)));
    helper.setProgram(powershell);
    helper.setArguments({QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
                         QStringLiteral("-EncodedCommand"), QString::fromLatin1(utf16.toBase64())});
#else
    const QString script_path = file.dir().filePath(QStringLiteral("apply-update.sh"));
    if (QFileInfo::exists(script_path) || QFileInfo(script_path).isSymLink()) return false;
    QSaveFile script(script_path);
    script.setDirectWriteFallback(false);
    const QByteArray contents(Scripts::mac_bundle);
    if (!script.open(QIODevice::WriteOnly) || script.write(contents) != contents.size() ||
        !script.commit()) return false;
    helper.setProgram(QStringLiteral("/bin/sh"));
    helper.setArguments({script_path, file.absoluteFilePath(), root, QString::number(parent_pid)});
#endif
    return helper.startDetached();
#else
    return false;
#endif
}
