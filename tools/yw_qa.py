#!/usr/bin/env python3
"""Local Linux movie replay QA. No game data is uploaded."""
import argparse
import hashlib
import itertools
import json
import math
import os
from pathlib import Path
import re
import shutil
import statistics
import struct
import subprocess
import tempfile
import time


def percentile(values, p):
    ordered = sorted(values)
    return ordered[max(0, math.ceil(p * len(ordered)) - 1)]


def summarize(path, discard=0):
    values = [float(line) for line in path.read_text().splitlines() if line.strip()]
    if any(not math.isfinite(x) or x < 0 for x in values):
        raise ValueError("invalid frame-time sample")
    values = values[discard:]
    if not values:
        raise ValueError("no samples after warmup")
    return {
        "metric": "system_frame_processing_ms_excluding_frame_limiter",
        "samples": len(values),
        "mean_ms": statistics.fmean(values),
        "p50_ms": percentile(values, .50),
        "p95_ms": percentile(values, .95),
        "p99_ms": percentile(values, .99),
        "max_ms": max(values),
        "over_16_67_ms": sum(x > 1000 / 60 for x in values),
        "over_33_33_ms": sum(x > 1000 / 30 for x in values),
        "over_50_ms": sum(x > 50 for x in values),
    }


def movie_title(path):
    with path.open("rb") as f:
        header = f.read(256)
    payload_size = path.stat().st_size - 256
    if len(header) != 256 or header[:4] != b"CTM\x1b" or payload_size <= 0 or payload_size % 7:
        raise ValueError("invalid CTM header or input record length")
    return f"{struct.unpack_from('<Q', header, 4)[0]:016X}"


def check_tree(root):
    """Reject links that could let the test write outside its private copy."""
    root = root.resolve(strict=True)
    for base, dirs, files in os.walk(root, followlinks=False):
        for name in dirs + files:
            p = Path(base) / name
            if p.is_symlink():
                target = Path(os.readlink(p))
                if target.is_absolute() or not p.resolve().is_relative_to(root):
                    raise ValueError(f"unsafe symlink: {p}")


RENDERERS = {"opengl": (1, "OpenGL"), "vulkan": (2, "Vulkan")}


def set_ini_section(path, section, settings):
    """Update only specified QSettings keys, preserving other sections."""
    lines = path.read_text(encoding="utf-8").splitlines() if path.exists() else []
    header = f"[{section}]"
    matches = [i for i, line in enumerate(lines) if line.strip() == header]
    if len(matches) > 1:
        raise ValueError(f"duplicate {header} in {path}")
    if matches:
        start = matches[0] + 1
        end = next((i for i in range(start, len(lines))
                    if lines[i].lstrip().startswith("[")), len(lines))
        kept = [line for line in lines[start:end]
                if line.split("=", 1)[0].strip() not in settings]
        lines[start:end] = [f"{k}={v}" for k, v in settings.items()] + kept
    else:
        lines += ["", header] + [f"{k}={v}" for k, v in settings.items()]
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def configure(user, title=None, renderer=None, resolution=None):
    config = user / "config" / "qt-config.ini"
    if not config.is_file():
        raise ValueError("portable config/qt-config.ini is required")
    # QSettings uses backslash-separated default keys; do not rewrite its other values.
    for ini in (user / "config").rglob("*.ini"):
        data = ini.read_text(encoding="utf-8")
        for value in re.findall(r"(?im)^\s*use_custom_storage\s*=\s*(.*?)\s*$", data):
            if value.lower() != "false":
                raise ValueError(f"custom storage must be disabled: {ini}")
    set_ini_section(config, "Debugging", {"record_frame_times": "true"})
    overrides = {}
    if renderer is not None:
        overrides["graphics_api"] = str(RENDERERS[renderer][0])
    if resolution is not None:
        overrides["resolution_factor"] = str(resolution)
    if overrides:
        if not title or not re.fullmatch(r"[0-9A-F]{16}", title):
            raise ValueError("invalid title ID for renderer overrides")
        keys = {k: v for k, v in overrides.items()}
        keys.update({k + r"\default": "false" for k in overrides})
        keys.update({k + r"\use_global": "true" for k in overrides})
        set_ini_section(config, "Renderer", keys)
        # Per-title settings otherwise override the global renderer or scale.
        custom = user / "config" / "custom" / f"{title}.ini"
        set_ini_section(custom, "Renderer",
                        {k + r"\use_global": "true" for k in overrides})


def logged_settings(logs):
    result = {}
    for key, value in re.findall(r"\b((?:Renderer|Core)_[A-Za-z0-9_]+): ([^\r\n]*)", logs):
        result[key] = value.strip()
    return result


def verify_settings(report, renderer, resolution):
    settings = report["logged_settings"]
    if renderer is not None and settings.get("Renderer_GraphicsAPI") != RENDERERS[renderer][1]:
        raise ValueError("requested renderer not confirmed by emulator configuration log")
    if resolution is not None and settings.get("Renderer_UseResolutionFactor") != str(resolution):
        raise ValueError("requested resolution not confirmed by emulator configuration log")


def sha256_file(path):
    digest = hashlib.sha256()
    with path.open("rb") as f:
        for block in iter(lambda: f.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def rss_kib(pid):
    try:
        match = re.search(r"(?m)^VmRSS:\s+(\d+)\s+kB", Path(f"/proc/{pid}/status").read_text())
        return int(match.group(1)) if match else 0
    except OSError:
        return 0


SURFACE_COUNTERS = ("new_surfaces", "recycled_surfaces", "custom_replacements",
                    "sentenced_surfaces", "gc_erased_surfaces", "pending_surfaces",
                    "peak_pending_surfaces", "gc_passes", "gc_retained_in_use",
                    "gc_retained_young", "match_hits", "match_misses")
SURFACE_FIELDS = ("generation", "frame") + SURFACE_COUNTERS
SURFACE_CUMULATIVE = tuple(k for k in SURFACE_COUNTERS
                           if k not in ("pending_surfaces", "peak_pending_surfaces"))


def normalize_surface_cache(sample):
    if not isinstance(sample, dict) or set(sample) != set(SURFACE_FIELDS):
        raise ValueError("invalid surface cache snapshot fields")
    result = {}
    for key in SURFACE_FIELDS:
        value = sample[key]
        if type(value) is int:
            number = value
        elif isinstance(value, str) and re.fullmatch(r"[0-9]+", value):
            number = int(value)
        else:
            raise ValueError(f"invalid surface cache counter: {key}")
        if not 0 <= number <= 2**64 - 1:
            raise ValueError(f"surface cache counter out of range: {key}")
        result[key] = number
    if (result["generation"] == 0 or
            result["peak_pending_surfaces"] < result["pending_surfaces"]):
        raise ValueError("invalid surface cache generation or pending count")
    return result


def surface_rates(counters):
    created = counters["new_surfaces"] + counters["recycled_surfaces"]
    matched = counters["match_hits"] + counters["match_misses"]
    return {"recycle_hit_rate": counters["recycled_surfaces"] / created if created else None,
            "match_hit_rate": counters["match_hits"] / matched if matched else None}


def surface_delta(first, last):
    first, last = normalize_surface_cache(first), normalize_surface_cache(last)
    if first["generation"] != last["generation"] or last["frame"] < first["frame"]:
        raise ValueError("surface cache generation changed or frame counter regressed")
    delta = {k: last[k] - first[k] for k in SURFACE_CUMULATIVE}
    if any(v < 0 for v in delta.values()):
        raise ValueError("surface cache counters regressed")
    return {"generation": last["generation"], "renderer_frames": last["frame"] - first["frame"],
            "delta": delta, "pending_start": first["pending_surfaces"],
            "pending_end": last["pending_surfaces"],
            "lifetime_peak_pending": last["peak_pending_surfaces"], **surface_rates(delta)}


def parse_surface_cache(logs):
    marker = "QA_SURFACE_CACHE_V1 "
    summaries = []
    for line in logs.splitlines():
        if marker not in line:
            continue
        payload = line.split(marker, 1)[1].strip()
        pairs = payload.split()
        if len(pairs) != len(SURFACE_FIELDS):
            raise ValueError("invalid surface cache log summary")
        entries = dict(part.split("=", 1) for part in pairs)
        sample = normalize_surface_cache(entries)
        if sample not in summaries:
            summaries.append(sample)
    # A reset/restore changes the renderer generation; don't silently mix workloads.
    if len(summaries) > 1:
        raise ValueError("multiple surface cache generations in one replay")
    return summaries[0] if summaries else None


def replay(args, reports=None):
    seed = args.profile.resolve(strict=True)
    source = seed / "user"
    if not source.is_dir() or source.is_symlink():
        raise ValueError("--profile must contain a real portable user directory")
    check_tree(source)
    game_relative = Path(args.game)
    if game_relative.is_absolute() or ".." in game_relative.parts:
        raise ValueError("--game must be relative to profile/user")
    if not (source / game_relative).is_file():
        raise ValueError("game file does not exist in profile/user")
    exe = args.exe.resolve(strict=True)
    movie = args.movie.resolve(strict=True)
    title = movie_title(movie)
    # Use the seed's filesystem, never /tmp or an implicit full-copy fallback.
    if subprocess.check_output(["findmnt", "-n", "-o", "FSTYPE", "-T", str(seed)],
                               text=True).strip() in ("tmpfs", "ramfs"):
        raise ValueError("RAM-backed QA profiles are unsuitable for this benchmark")
    run = Path(tempfile.mkdtemp(prefix="azahar-qa-run-", dir=seed.parent))
    print(f"Run directory: {run}", flush=True)
    user = run / "user"
    subprocess.run(["cp", "-a", "--reflink=always", "--", str(source), str(user)], check=True)
    check_tree(user)
    configure(user, title, args.renderer, args.resolution)
    # Preserve the input fixture even if the frontend changes it.
    fixture = run / "fixture.ctm"
    shutil.copyfile(movie, fixture)
    log_dir = user / "log"
    # Separate prior logs from this run to prevent false success on stale completion markers.
    if log_dir.is_symlink() or (log_dir.exists() and not log_dir.is_dir()):
        raise ValueError("portable log path must be a directory, not a link")
    if log_dir.exists():
        log_dir.rename(run / "seed-log")
    log_dir.mkdir()
    env = dict(os.environ, HOME=str(run), XDG_DATA_HOME=str(run / "xdg-data"),
               XDG_CONFIG_HOME=str(run / "xdg-config"), XDG_CACHE_HOME=str(run / "xdg-cache"),
               QT_QPA_PLATFORM=args.qt_platform, AZAHAR_YW_QA_GPU_STATS="1")
    cmd = [str(exe), "--qa-exit-after-movie", "--movie-play", str(fixture),
           "--windowed", str(user / game_relative)]
    peak = 0
    start = time.monotonic()
    timed_out = False
    with (run / "console.log").open("wb") as console:
        proc = subprocess.Popen(cmd, cwd=run, env=env, stdout=console, stderr=subprocess.STDOUT)
        try:
            while proc.poll() is None:
                peak = max(peak, rss_kib(proc.pid))
                if time.monotonic() - start > args.timeout:
                    timed_out = True
                    break
                time.sleep(.25)
        finally:
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()
    report = {"title_id": title, "exit_code": proc.returncode, "timeout": timed_out,
              "wall_seconds_including_boot_and_shutdown": time.monotonic() - start,
              "sampled_peak_rss_kib": peak, "qt_platform": args.qt_platform,
              "movie_completed": False, "pass": False,
              "renderer": args.renderer, "resolution": args.resolution,
              "discard_frames": args.discard_frames, "run_dir": str(run)}
    logs = (run / "console.log").read_text(errors="replace")
    current_log = log_dir / "azahar_log.txt"
    if current_log.is_file():
        logs += "\n" + current_log.read_text(errors="replace")
    report["logged_settings"] = logged_settings(logs)
    report["movie_completed"] = "Playback finished" in logs
    report["input_desync_reported"] = "playback will be out of sync" in logs
    csvs = list(log_dir.glob(f"*_{title}.csv"))
    try:
        verify_settings(report, args.renderer, args.resolution)
        if len(csvs) != 1:
            raise ValueError(f"expected one new frame-time CSV, got {len(csvs)}")
        report["surface_cache"] = parse_surface_cache(logs)
        if report["surface_cache"] is not None:
            report["surface_cache_rates"] = surface_rates(report["surface_cache"])
        report["frame_times"] = summarize(csvs[0], args.discard_frames)
        report["csv"] = str(csvs[0].relative_to(run))
        report["pass"] = (not timed_out and proc.returncode == 0 and report["movie_completed"]
                          and not report["input_desync_reported"])
    except (ValueError, OSError) as error:
        report["error"] = str(error)
    (run / "report.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))
    if reports is not None:
        reports.append(report)
    return 0 if report["pass"] else 1


METRICS = ("mean_ms", "p50_ms", "p95_ms", "p99_ms", "max_ms")


def aggregate(trials):
    if not trials or not all(t["pass"] for t in trials):
        return {"pass": False, "trials": len(trials)}
    settings = trials[0]["logged_settings"]
    if any(t["logged_settings"] != settings for t in trials):
        return {"pass": False, "trials": len(trials), "error": "settings changed between trials"}
    result = {"pass": True, "trials": len(trials), "logged_settings": settings,
              "median": {key: statistics.median(t["frame_times"][key] for t in trials)
                         for key in METRICS},
              "sampled_peak_rss_kib": max(t["sampled_peak_rss_kib"] for t in trials)}
    if all(t.get("surface_cache") is not None for t in trials):
        samples = [normalize_surface_cache(t["surface_cache"]) for t in trials]
        rates = [surface_rates(s) for s in samples]
        result["surface_cache_median"] = {
            key: statistics.median(s[key] for s in samples)
            for key in ("frame",) + SURFACE_COUNTERS}
        result["surface_cache_rates_median"] = {
            key: statistics.median(r[key] for r in rates) if all(r[key] is not None for r in rates)
            else None for key in ("recycle_hit_rate", "match_hit_rate")}
    return result


def compare(baseline, candidate):
    if not baseline["pass"] or not candidate["pass"]:
        return {"comparable": False, "reason": "failed trial"}
    if baseline["logged_settings"] != candidate["logged_settings"]:
        return {"comparable": False, "reason": "logged configuration differs"}
    changes = {}
    for key in METRICS:
        old, new = baseline["median"][key], candidate["median"][key]
        changes[key] = {"baseline": old, "candidate": new,
                        "delta_ms": new - old,
                        "delta_percent": (new - old) / old * 100 if old else None}
    result = {"comparable": True, "metrics": changes}
    old_cache = baseline.get("surface_cache_median")
    new_cache = candidate.get("surface_cache_median")
    if old_cache is None or new_cache is None:
        result["surface_cache_comparison"] = {
            "comparable": False, "reason": "surface telemetry missing from one or both builds"}
    else:
        result["surface_cache_comparison"] = {
            "comparable": True,
            "scope": "whole renderer lifetime, including startup; not warmup trimmed",
            "baseline": old_cache, "candidate": new_cache,
            "delta": {k: new_cache[k] - old_cache[k] for k in SURFACE_COUNTERS},
            "baseline_rates": baseline["surface_cache_rates_median"],
            "candidate_rates": candidate["surface_cache_rates_median"]}
    return result


def matrix(args):
    # Use one seed and movie; clone fresh for every trial. Alternate build order.
    if len(set(args.renderers)) != len(args.renderers) or len(set(args.resolutions)) != len(args.resolutions):
        raise ValueError("matrix axes must not contain duplicates")
    if args.repeat < 1:
        raise ValueError("repeat must be positive")
    executables = {"candidate": args.exe.resolve(strict=True)}
    if args.baseline_exe:
        executables["baseline"] = args.baseline_exe.resolve(strict=True)
    movie = args.movie.resolve(strict=True)
    output = args.output.resolve()
    # Do not overwrite previous results or create outputs inside the seed.
    seed = args.profile.resolve(strict=True)
    if output.is_relative_to(seed):
        raise ValueError("matrix report must be outside the seed")
    summary = {"title_id": movie_title(movie), "movie_sha256": sha256_file(movie),
               "seed": str(seed), "game": args.game, "qt_platform": args.qt_platform,
               "discard_frames": args.discard_frames, "repeat": args.repeat,
               "builds": {k: {"path": str(v), "sha256": sha256_file(v)}
                          for k, v in executables.items()}, "cells": [], "pass": False}
    # Reserve a fresh path, refusing overwrite.
    with output.open("x", encoding="utf-8") as f:
        json.dump(summary, f, indent=2)
        f.write("\n")
    def save():
        # Replace only the report created by this invocation.
        tmp = output.with_name(output.name + ".partial")
        with tmp.open("x", encoding="utf-8") as f:
            json.dump(summary, f, indent=2)
            f.write("\n")
        os.replace(tmp, output)

    for renderer, resolution in itertools.product(args.renderers, args.resolutions):
        trials = {key: [] for key in executables}
        cell = {"renderer": renderer, "resolution": resolution, "runs": trials}
        summary["cells"].append(cell)
        for index in range(args.repeat):
            order = list(executables)
            if index % 2:
                order.reverse()
            for name in order:
                options = argparse.Namespace(**vars(args))
                options.exe = executables[name]
                options.renderer = renderer
                options.resolution = resolution
                print(f"Matrix: {renderer} {resolution}x {name} trial {index + 1}/{args.repeat}",
                      flush=True)
                try:
                    replay(options, trials[name])
                except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError) as error:
                    trials[name].append({"pass": False, "error": str(error)})
                save()
                if not trials[name][-1]["pass"]:
                    cell["error"] = "stopped after failed trial"
                    save()
                    return 1
        cell["aggregates"] = {k: aggregate(v) for k, v in trials.items()}
        cell["pass"] = all(v["pass"] for v in cell["aggregates"].values())
        if "baseline" in executables:
            cell["comparison"] = compare(cell["aggregates"]["baseline"],
                                         cell["aggregates"]["candidate"])
            cell["pass"] &= cell["comparison"]["comparable"]
        save()
        if not cell["pass"]:
            return 1
    summary["pass"] = True
    save()
    print(f"Matrix report: {output}")
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    analyze = sub.add_parser("analyze", help="summarize an existing frame-time CSV")
    analyze.add_argument("csv", type=Path)
    run = sub.add_parser("replay", help="clone a portable profile and replay one CTM")
    batch = sub.add_parser("matrix", help="repeat renderer/resolution combinations")
    for command in (run, batch):
        command.add_argument("--profile", type=Path, required=True)
        command.add_argument("--exe", type=Path, required=True)
        command.add_argument("--movie", type=Path, required=True)
        command.add_argument("--game", required=True, help="game path relative to profile/user")
        command.add_argument("--qt-platform", choices=["wayland", "xcb"], default="wayland")
        command.add_argument("--timeout", type=float, default=300)
    run.add_argument("--renderer", choices=RENDERERS)
    run.add_argument("--resolution", type=int, choices=range(1, 19))
    batch.add_argument("--renderers", nargs="+", choices=RENDERERS, default=["vulkan", "opengl"])
    batch.add_argument("--resolutions", nargs="+", type=int, choices=range(1, 19), default=[1, 3, 5])
    batch.add_argument("--repeat", type=int, default=3)
    batch.add_argument("--baseline-exe", type=Path)
    batch.add_argument("--output", type=Path, required=True)
    for command in (analyze, run, batch):
        command.add_argument("--discard-frames", type=int, default=0)
    args = parser.parse_args()
    if args.discard_frames < 0 or (args.command != "analyze" and
                                  (not math.isfinite(args.timeout) or args.timeout <= 0)):
        parser.error("discard-frames must be nonnegative and timeout finite and positive")
    try:
        if args.command == "analyze":
            print(json.dumps(summarize(args.csv, args.discard_frames), indent=2))
            return 0
        return matrix(args) if args.command == "matrix" else replay(args)
    except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"QA failed: {error}\n")


if __name__ == "__main__":
    raise SystemExit(main())
