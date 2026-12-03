// Copyright 2025 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

#pragma once

#include <functional>
#include <optional>
#include <QByteArray>
#include <QString>
#include <QUrl>
#include <string>

namespace UpdateChecker {
std::optional<std::string> GetLatestRelease(bool);

enum class InstallKind { Archive, WindowsInstaller, AppImage };

struct UpdateAsset {
    QString name;
    QUrl url;
    QByteArray sha256;
    qint64 size;
    InstallKind kind;
};

// Resolve only a unique matching asset from the exact published release.
std::optional<UpdateAsset> GetUpdateAsset(const QString& tag, InstallKind kind);
// Destination must not exist; commit only after size and hash validation.
bool DownloadUpdate(const UpdateAsset& asset, const QString& destination,
                    const std::function<bool(qint64, qint64)>& progress);
// Validate the current portable/bundle location before closing the main application.
std::optional<QString> ArchiveInstallRoot(const QString& executable, const QString& user_directory);
// Launch a separate helper that waits for the current PID to exit, then applies the verified ZIP.
bool StartArchiveUpdate(const QString& verified_file, const QString& root,
                        const QString& user_directory, qint64 parent_pid);
// Launch an independent Windows helper that waits for process exit before starting the installer.
bool StartWindowsInstaller(const QString& verified_file, qint64 parent_pid);
// Replace the running AppImage atomically, preserving an old copy.
bool InstallAppImage(const QString& verified_file, const QString& appimage,
                     const std::function<bool(qint64, qint64)>& progress);
}
