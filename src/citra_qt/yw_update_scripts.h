// Copyright 2026 Azahar Emulator Project
// Licensed under GPLv3 or any later version
#pragma once

namespace UpdateChecker::Scripts {
inline constexpr auto windows_portable = R"YWUPDATE($ErrorActionPreference = 'Stop'
$archive = $env:AZAHAR_YW_UPDATE_ARCHIVE
$root = $env:AZAHAR_YW_UPDATE_ROOT
$userDir = $env:AZAHAR_YW_UPDATE_USER
$parentId = [int]$env:AZAHAR_YW_UPDATE_PID
$log = Join-Path (Split-Path -Parent $archive) 'update.log'
$work = $null
$journal = New-Object 'System.Collections.Generic.List[object]'
$created = New-Object 'System.Collections.Generic.List[string]'
$comparison = [StringComparison]::OrdinalIgnoreCase

function Write-Log($message) {
    # Logging errors must not prevent restoration of the original files.
    try { Add-Content -LiteralPath $log -Value $message } catch { }
}
function Assert-Plain($path) {
    if (Test-Path -LiteralPath $path) {
        $item = Get-Item -LiteralPath $path -Force
        if (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) {
            throw "Reparse point: $path"
        }
    }
}
function Ensure-Directory($path) {
    if ([IO.Directory]::Exists($path)) {
        Assert-Plain $path
        return
    }
    Ensure-Directory ([IO.Path]::GetDirectoryName($path))
    [void][IO.Directory]::CreateDirectory($path)
    $created.Add($path)
}
function Is-Within($path, $base) {
    return $path.Equals($base, $comparison) -or
        $path.StartsWith($base.TrimEnd('\') + '\', $comparison)
}
try {
    $root = [IO.Path]::GetFullPath($root).TrimEnd('\')
    $userDir = [IO.Path]::GetFullPath($userDir).TrimEnd('\')
    if ($root -eq [IO.Path]::GetPathRoot($root).TrimEnd('\') -or
        !(Test-Path -LiteralPath (Join-Path $root 'azahar.exe') -PathType Leaf) -or
        (Test-Path -LiteralPath (Join-Path $root 'uninst.exe'))) {
        throw 'Not a portable Azahar installation'
    }
    for ($p = $root; $p; $p = [IO.Path]::GetDirectoryName($p)) { Assert-Plain $p }
    Assert-Plain (Join-Path $root 'azahar.exe')
    $lockPath = Join-Path $root '.azahar-yw-update.lock'
    Assert-Plain $lockPath
    # Keep this handle open until the helper exits; other helpers fail closed.
    $lock = [IO.File]::Open($lockPath, [IO.FileMode]::OpenOrCreate,
        [IO.FileAccess]::ReadWrite, [IO.FileShare]::None)
    $parent = Get-Process -Id $parentId -ErrorAction SilentlyContinue
    if ($parent) { Wait-Process -InputObject $parent -Timeout 120 -ErrorAction Stop }
    # Refuse another instance of this installation. Locked files also cause rollback.
    foreach ($process in @(Get-Process -Name azahar -ErrorAction SilentlyContinue)) {
        if (!$process.Path -or $process.Path.Equals((Join-Path $root 'azahar.exe'), $comparison)) {
            throw 'Another Azahar instance is running'
        }
    }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $work = Join-Path $root ('.azahar-yw-update-' + [Guid]::NewGuid().ToString('N'))
    $stage = Join-Path $work 'new'
    $backup = Join-Path $work 'previous'
    [void][IO.Directory]::CreateDirectory($stage)
    [void][IO.Directory]::CreateDirectory($backup)
    $zip = [IO.Compression.ZipFile]::OpenRead($archive)
    try {
        if ($zip.Entries.Count -gt 20000) { throw 'Too many archive entries' }
        $total = 0L
        $seen = New-Object 'System.Collections.Generic.HashSet[string]' ([StringComparer]::OrdinalIgnoreCase)
        foreach ($entry in $zip.Entries) {
            $name = $entry.FullName
            if ($name -match '[\\:\x00-\x1f]' -or $name.StartsWith('/') -or
                $name.Split('/') -contains '..' -or $name.Split('/') -contains '.' -or
                (([int64]$entry.ExternalAttributes -shr 16) -band 0xF000) -eq 0xA000) {
                throw "Unsafe ZIP entry: $name"
            }
            $normalized = $name.TrimEnd('/')
            if (!$normalized -or !$seen.Add($normalized)) { throw 'Duplicate ZIP entry' }
            foreach ($part in $normalized.Split('/')) {
                if (!$part -or $part.EndsWith('.') -or $part.EndsWith(' ') -or
                    $part -match '[<>|?*"]' -or
                    $part -match '^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(\.|$)') {
                    throw "Invalid Windows path component: $part"
                }
            }
            $total += $entry.Length
            if ($total -gt 4294967296L) { throw 'Expanded archive too large' }
        }
        [IO.Compression.ZipFileExtensions]::ExtractToDirectory($zip, $stage)
    } finally { $zip.Dispose() }

    $payload = $stage
    if (!(Test-Path -LiteralPath (Join-Path $payload 'azahar.exe') -PathType Leaf)) {
        $children = @(Get-ChildItem -LiteralPath $stage -Force)
        if ($children.Count -ne 1 -or !$children[0].PSIsContainer) { throw 'Unexpected ZIP layout' }
        $payload = $children[0].FullName
    }
    if (!(Test-Path -LiteralPath (Join-Path $payload 'azahar.exe') -PathType Leaf)) {
        throw 'Missing azahar.exe'
    }
    # Preflight all destinations before moving a single installed file.
    $files = @(Get-ChildItem -LiteralPath $payload -File -Force -Recurse)
    foreach ($file in $files) {
        Assert-Plain $file.FullName
        $relative = $file.FullName.Substring($payload.Length + 1)
        $first = $relative.Split('\')[0]
        if ($first -eq 'user' -or $first -eq 'uninst.exe' -or
            $first.StartsWith('.azahar-yw-update', $comparison)) {
            throw "Unexpected payload path: $relative"
        }
        $target = Join-Path $root $relative
        if (!(Is-Within $target $root) -or (Is-Within $target $userDir)) {
            throw "Protected destination: $target"
        }
        for ($p = $target; $p -and !$p.Equals($root, $comparison); $p = [IO.Path]::GetDirectoryName($p)) {
            Assert-Plain $p
            if ($p -ne $target -and [IO.File]::Exists($p)) { throw "Directory conflict: $p" }
        }
        if ([IO.Directory]::Exists($target)) { throw "File conflict: $target" }
    }
    foreach ($file in $files) {
        $relative = $file.FullName.Substring($payload.Length + 1)
        $target = Join-Path $root $relative
        $saved = Join-Path $backup $relative
        Ensure-Directory ([IO.Path]::GetDirectoryName($target))
        $record = [pscustomobject]@{ target = $target; saved = $saved; movedOld = $false; movedNew = $false }
        $journal.Add($record)
        if ([IO.File]::Exists($target)) {
            [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($saved))
            Write-Log "BACKUP $target -> $saved"
            [IO.File]::Move($target, $saved)
            $record.movedOld = $true
        }
        Write-Log "INSTALL $target"
        [IO.File]::Move($file.FullName, $target)
        $record.movedNew = $true
    }
    Write-Log "COMPLETE; previous files: $backup"
} catch {
    Write-Log "ERROR $_"
    $rollbackOK = $true
    for ($i = $journal.Count - 1; $i -ge 0; $i--) {
        $record = $journal[$i]
        try {
            if ($record.movedNew) { [IO.File]::Delete($record.target) }
            if ($record.movedOld) { [IO.File]::Move($record.saved, $record.target) }
        } catch { $rollbackOK = $false; Write-Log "ROLLBACK ERROR $_" }
    }
    for ($i = $created.Count - 1; $i -ge 0; $i--) {
        try { [IO.Directory]::Delete($created[$i], $false) } catch { }
    }
    Write-Log "ROLLBACK $rollbackOK; workspace: $work"
    try {
        Add-Type -AssemblyName System.Windows.Forms
        [void][System.Windows.Forms.MessageBox]::Show("Update failed. Rollback: $rollbackOK. Log: $log", 'Azahar update')
    } catch { }
    exit 1
}
try {
    Start-Process -FilePath (Join-Path $root 'azahar.exe') -WorkingDirectory $root
} catch { Write-Log "RESTART ERROR $_" }
)YWUPDATE";
inline constexpr auto mac_bundle = R"YWUPDATE(#!/bin/sh
set -eu
archive=$1
app=$2
parent=$3
log="$(dirname "$archive")/update.log"
exec >>"$log" 2>&1
stage=""
backup=""
old_moved=0
new_moved=0
committed=0
lock=""
finish() {
    rc=$?
    trap - EXIT
    if [ "$committed" -eq 0 ]; then
        if [ "$new_moved" -eq 1 ] && [ ! -e "$stage/Azahar.app" ]; then
            /bin/mv "$app" "$stage/Azahar.app" || true
        fi
        if [ "$old_moved" -eq 1 ] && [ ! -e "$app" ]; then
            /bin/mv "$backup" "$app" || true
        fi
        printf 'Update failed; workspace=%s backup=%s status=%s\n' "$stage" "$backup" "$rc"
        /usr/bin/open -R "$log" || true
    fi
    if [ -n "$lock" ]; then /bin/rmdir "$lock" || true; fi
    exit "$rc"
}
trap finish EXIT
case "$app" in /*/Azahar.app|/*/azahar.app) ;; *) exit 1;; esac
[ -d "$app/Contents/MacOS" ] && [ -x "$app/Contents/MacOS/azahar" ]
[ ! -L "$app" ] && [ ! -L "$app/Contents" ]
parent_dir=$(/usr/bin/dirname "$app")
[ "$(cd "$parent_dir" && /bin/pwd -P)" = "$parent_dir" ]
[ -w "$parent_dir" ]
lock_candidate="$app.yw-update-lock"
# mkdir is exclusive; do not remove another helper's lock on failure.
/bin/mkdir "$lock_candidate"
lock=$lock_candidate
i=0
while /bin/kill -0 "$parent" 2>/dev/null; do
    i=$((i+1))
    [ "$i" -lt 120 ] || exit 1
    /bin/sleep 1
done
# Conservative: do not modify a bundle while any Azahar is running.
if /usr/bin/pgrep -x azahar >/dev/null 2>&1; then exit 1; fi
# Reject unexpected or unsafe names before extracting the trusted release ZIP.
stage=$(/usr/bin/mktemp -d "$parent_dir/.azahar-yw-update.XXXXXXXX")
backup="$stage/previous.app"
/usr/bin/unzip -Z1 "$archive" > "$stage/entries"
[ "$(/usr/bin/wc -l < "$stage/entries")" -le 20000 ]
while IFS= read -r entry; do
    case "$entry" in
        /*|*\\*|../*|*/../*|*/..|./*|*/./*|*/.) exit 1 ;;
    esac
done < "$stage/entries"
/bin/mkdir "$stage/extract"
/usr/bin/ditto -x -k "$archive" "$stage/extract"
# Releases may contain an outer packaging directory. Require one actual app.
candidate="$stage/extract/Azahar.app"
if [ ! -d "$candidate" ]; then
    candidate="$stage/extract/azahar.app"
fi
if [ ! -d "$candidate" ]; then
    count=0
    for item in "$stage/extract"/*/Azahar.app "$stage/extract"/*/azahar.app; do
        [ -d "$item" ] || continue
        candidate=$item
        count=$((count+1))
    done
    [ "$count" -eq 1 ]
fi
[ ! -L "$candidate" ] && [ ! -L "$candidate/Contents" ]
[ -x "$candidate/Contents/MacOS/azahar" ]
/usr/bin/codesign --verify --deep --strict "$candidate"
/bin/mv "$candidate" "$stage/Azahar.app"
# Keep backup on the same filesystem; never remove it automatically.
/bin/mv "$app" "$backup"
old_moved=1
/bin/mv "$stage/Azahar.app" "$app"
new_moved=1
committed=1
printf 'Update complete; previous app: %s\n' "$backup"
/usr/bin/open "$app" || true
)YWUPDATE";
} // namespace UpdateChecker::Scripts
