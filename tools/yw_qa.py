#!/usr/bin/env python3
"""Local Linux movie replay QA. No game data is uploaded."""
import argparse
import json
import math
import os
from pathlib import Path
import re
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


def configure(user):
    config = user / "config" / "qt-config.ini"
    if not config.is_file():
        raise ValueError("portable config/qt-config.ini is required")
    # QSettings uses backslash-separated default keys; do not rewrite its other values.
    for ini in (user / "config").rglob("*.ini"):
        data = ini.read_text(encoding="utf-8")
        for value in re.findall(r"(?im)^\s*use_custom_storage\s*=\s*(.*?)\s*$", data):
            if value.lower() != "false":
                raise ValueError(f"custom storage must be disabled: {ini}")
    data = config.read_text(encoding="utf-8")
    match = re.search(r"(?m)^\[Debugging\]\s*$", data)
    if match:
        next_section = re.search(r"(?m)^\[", data[match.end():])
        end = match.end() + next_section.start() if next_section else len(data)
        body = data[match.end():end]
        body = re.sub(r"(?m)^\s*record_frame_times\s*=.*(?:\n|$)", "\n", body)
        data = data[:match.end()] + "\nrecord_frame_times=true\n" + body + data[end:]
    else:
        data += "\n[Debugging]\nrecord_frame_times=true\n"
    config.write_text(data, encoding="utf-8")


def rss_kib(pid):
    try:
        match = re.search(r"(?m)^VmRSS:\s+(\d+)\s+kB", Path(f"/proc/{pid}/status").read_text())
        return int(match.group(1)) if match else 0
    except OSError:
        return 0


def replay(args):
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
    configure(user)
    # Preserve the input fixture even if the frontend changes it.
    fixture = run / "fixture.ctm"
    subprocess.run(["cp", "--reflink=always", "--", str(movie), str(fixture)],
                   check=True) if movie.parent == seed.parent else fixture.write_bytes(movie.read_bytes())
    log_dir = user / "log"
    log_dir.mkdir(exist_ok=True)
    before = {p.name: (p.stat().st_mtime_ns, p.stat().st_size) for p in log_dir.glob("*.csv")}
    env = dict(os.environ, HOME=str(run), XDG_DATA_HOME=str(run / "xdg-data"),
               XDG_CONFIG_HOME=str(run / "xdg-config"), XDG_CACHE_HOME=str(run / "xdg-cache"),
               QT_QPA_PLATFORM=args.qt_platform)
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
              "movie_completed": False, "pass": False}
    logs = (run / "console.log").read_text(errors="replace")
    current_log = log_dir / "azahar_log.txt"
    if current_log.is_file():
        logs += "\n" + current_log.read_text(errors="replace")
    report["movie_completed"] = "Playback finished" in logs
    report["input_desync_reported"] = "playback will be out of sync" in logs
    csvs = [p for p in log_dir.glob(f"*_{title}.csv")
            if before.get(p.name) != (p.stat().st_mtime_ns, p.stat().st_size)]
    try:
        if len(csvs) != 1:
            raise ValueError(f"expected one new frame-time CSV, got {len(csvs)}")
        report["frame_times"] = summarize(csvs[0], args.discard_frames)
        report["csv"] = str(csvs[0].relative_to(run))
        report["pass"] = (not timed_out and proc.returncode == 0 and report["movie_completed"]
                          and not report["input_desync_reported"])
    except (ValueError, OSError) as error:
        report["error"] = str(error)
    (run / "report.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps(report, indent=2))
    return 0 if report["pass"] else 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    analyze = sub.add_parser("analyze", help="summarize an existing frame-time CSV")
    analyze.add_argument("csv", type=Path)
    run = sub.add_parser("replay", help="clone a portable profile and replay one CTM")
    run.add_argument("--profile", type=Path, required=True)
    run.add_argument("--exe", type=Path, required=True)
    run.add_argument("--movie", type=Path, required=True)
    run.add_argument("--game", required=True, help="game path relative to profile/user")
    run.add_argument("--qt-platform", choices=["wayland", "xcb"], default="wayland")
    run.add_argument("--timeout", type=float, default=300)
    for command in (analyze, run):
        command.add_argument("--discard-frames", type=int, default=0)
    args = parser.parse_args()
    if args.discard_frames < 0 or (args.command == "replay" and
                                  (not math.isfinite(args.timeout) or args.timeout <= 0)):
        parser.error("discard-frames must be nonnegative and timeout finite and positive")
    try:
        if args.command == "analyze":
            print(json.dumps(summarize(args.csv, args.discard_frames), indent=2))
            return 0
        return replay(args)
    except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"QA failed: {error}\n")


if __name__ == "__main__":
    raise SystemExit(main())
