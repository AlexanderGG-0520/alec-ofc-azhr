#!/usr/bin/env python3
"""Read-only checks before launching local Azahar YW QA."""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

import yw_qa

GIB = 1024**3
PRODUCTION_NAMES = {"azahar-alpha", "azahar-omega"}


def filesystem(path):
    return subprocess.check_output(
        ["findmnt", "-n", "-o", "FSTYPE", "-T", str(path)], text=True).strip()


def memory_available():
    match = re.search(r"(?m)^MemAvailable:\s+(\d+)\s+kB$", Path("/proc/meminfo").read_text())
    if not match:
        raise ValueError("MemAvailable unavailable")
    return int(match.group(1)) * 1024


def validate_paths(profile, game, exe):
    seed = profile.resolve(strict=True)
    if PRODUCTION_NAMES.intersection(part.lower() for part in seed.parts):
        raise ValueError("production profile path refused; use an approved separate QA seed")
    source = seed / "user"
    if not source.is_dir() or source.is_symlink():
        raise ValueError("profile must contain a real portable user directory")
    if seed.name.startswith(("azahar-qa-live-", "azahar-qa-run-")):
        raise ValueError("use an immutable seed, not a previous mutable run")
    yw_qa.check_tree(source)
    config = source / "config" / "qt-config.ini"
    if not config.is_file():
        raise ValueError("portable config/qt-config.ini missing")
    for ini in (source / "config").rglob("*.ini"):
        for value in re.findall(r"(?im)^\s*use_custom_storage\s*=\s*(.*?)\s*$",
                                ini.read_text(encoding="utf-8")):
            if value.lower() != "false":
                raise ValueError(f"custom storage must be disabled: {ini}")
    relative = Path(game)
    if relative.is_absolute() or ".." in relative.parts:
        raise ValueError("game must be relative to profile/user")
    target = (source / relative).resolve(strict=True)
    if not target.is_relative_to(source) or not target.is_file() or target.stat().st_size == 0:
        raise ValueError("game must be a nonempty file inside the QA seed")
    if target.suffix.lower() in (".cia", ".tmd", ".cst", ".ctm"):
        raise ValueError("select executable game content, not an archive/metadata/state/movie")
    binary = exe.resolve(strict=True)
    if not binary.is_file() or not os.access(binary, os.X_OK):
        raise ValueError("candidate executable is not runnable")
    if binary.is_relative_to(seed):
        raise ValueError("candidate executable must be outside the QA seed")
    return seed, source, target, binary


def preflight(args):
    if args.min_disk_gib < 1 or args.min_memory_gib < 1:
        raise ValueError("minimum headroom must be positive")
    seed, source, game, exe = validate_paths(args.profile, args.game, args.exe)
    filesystems = {label: filesystem(path) for label, path in
                   (("seed", seed), ("user", source), ("run_parent", seed.parent))}
    if any(not fs or fs in ("tmpfs", "ramfs") for fs in filesystems.values()):
        raise ValueError("RAM-backed or unknown filesystem refused")
    if len(set(filesystems.values())) != 1 or source.stat().st_dev != seed.parent.stat().st_dev:
        raise ValueError("seed and run parent must be on the same disk filesystem/device")
    disk = shutil.disk_usage(seed.parent).free
    memory = memory_available()
    issues = []
    if disk < args.min_disk_gib * GIB:
        issues.append("insufficient free disk space")
    if memory < args.min_memory_gib * GIB:
        issues.append("insufficient available memory")
    if not os.access(seed.parent, os.W_OK | os.X_OK):
        issues.append("run parent is not writable/searchable")
    if args.qt_platform == "wayland" and not os.environ.get("WAYLAND_DISPLAY"):
        issues.append("WAYLAND_DISPLAY is missing")
    if args.qt_platform == "xcb" and not os.environ.get("DISPLAY"):
        issues.append("DISPLAY is missing")
    return {"ok": not issues, "issues": issues, "profile": str(seed),
            "game": str(game.relative_to(source)), "game_bytes": game.stat().st_size,
            "exe": str(exe), "filesystems": filesystems,
            "disk_free_bytes": disk, "memory_available_bytes": memory,
            "min_disk_gib": args.min_disk_gib, "min_memory_gib": args.min_memory_gib,
            "qt_platform": args.qt_platform,
            "reflink_verified": False,
            "notes": ["read-only check; no clone or launch performed",
                      "filesystem type alone cannot prove reflink support",
                      "seed completeness, closed state and offline settings require verification",
                      "display environment variables do not prove desktop access",
                      "headroom thresholds are preliminary, not a capacity guarantee"]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--profile", type=Path, required=True)
    parser.add_argument("--game", required=True, help="game path relative to profile/user")
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--qt-platform", choices=["wayland", "xcb"], default="wayland")
    parser.add_argument("--min-disk-gib", type=int, default=5)
    parser.add_argument("--min-memory-gib", type=int, default=4)
    args = parser.parse_args()
    try:
        result = preflight(args)
    except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError) as error:
        result = {"ok": False, "error": str(error)}
    print(json.dumps(result, indent=2))
    return 0 if result["ok"] else 1


if __name__ == "__main__":
    sys.exit(main())
