#!/usr/bin/env python3
"""Local, opt-in Azahar YW control for agents such as Codex CLI (Linux)."""
import argparse
import json
import math
import os
from pathlib import Path
import shutil
import stat
import struct
import subprocess
import sys
import tempfile
import time
import uuid

import yw_qa

COMMANDS = ("status", "pause", "resume", "advance", "stop", "quit", "input-release")
BUTTONS = {name: 1 << i for i, name in enumerate(
    ("A", "B", "SELECT", "START", "RIGHT", "LEFT", "UP", "DOWN", "R", "L", "X", "Y"))}


def input_payload(buttons, circle, touch, polls):
    x, y = circle
    if not all(math.isfinite(v) for v in circle) or x*x + y*y > 1.000000001:
        raise ValueError("circle pad must be within the unit circle")
    cx, cy = round(x * 154), round(y * 154)
    # Rounding near the edge can otherwise exceed the calibrated raw radius.
    while cx*cx + cy*cy > 154*154:
        if abs(cx) >= abs(cy):
            cx -= 1 if cx > 0 else -1
        else:
            cy -= 1 if cy > 0 else -1
    if not 1 <= polls <= 7020:
        raise ValueError("polls must be in 1..7020")
    tx, ty = touch if touch is not None else (0, 0)
    if not 0 <= tx < 320 or not 0 <= ty < 240:
        raise ValueError("touch coordinates must be inside 320x240")
    return {"buttons": sum(BUTTONS[b] for b in set(buttons)),
            "circle_x": cx, "circle_y": cy, "touch_x": tx, "touch_y": ty,
            "touch": touch is not None, "polls": polls}


def control_path(run):
    run = run.resolve(strict=True)
    control = run / ".yw-qa-control"
    info = control.lstat()
    if (not run.name.startswith("azahar-qa-live-") or not stat.S_ISDIR(info.st_mode)
            or info.st_uid != os.getuid() or info.st_mode & 0o077):
        raise ValueError("not a private QA live-control directory")
    return control


def call(run, command, timeout=5, fields=None):
    if command not in COMMANDS and command not in ("input", "screenshot", "state-save", "state-load"):
        raise ValueError("unknown command")
    if not math.isfinite(timeout) or timeout <= 0:
        raise ValueError("timeout must be finite and positive")
    control = control_path(run)
    request_id = uuid.uuid4().hex
    request = control / f"{request_id}.request.json"
    response = control / f"{request_id}.response.json"
    staging = control / f"{request_id}.tmp"
    payload = {"protocol": 1, "id": request_id, "command": command}
    if fields is not None:
        allowed = {"input": {"buttons", "circle_x", "circle_y",
                             "touch_x", "touch_y", "touch", "polls"},
                   "screenshot": {"screen", "scale"},
                   "state-save": {"slot"}, "state-load": {"slot"}}
        if command not in allowed or set(fields) != allowed[command]:
            raise ValueError("invalid command fields")
        payload.update(fields)
    try:
        with staging.open("x", encoding="utf-8") as stream:
            json.dump(payload, stream)
        os.replace(staging, request)
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            if response.is_file():
                result = json.loads(response.read_text())
                if (not isinstance(result, dict) or result.get("protocol") != 1
                        or result.get("id") != request_id or type(result.get("ok")) is not bool):
                    raise ValueError("invalid reply")
                if command == "status" and result["ok"]:
                    pid = result.get("pid")
                    if isinstance(pid, int) and pid > 0:
                        result["rss_kib"] = yw_qa.rss_kib(pid)
                return result
            time.sleep(.05)
        raise TimeoutError("no reply; a claimed command might still execute, do not retry mutations automatically")
    finally:
        staging.unlink(missing_ok=True)
        request.unlink(missing_ok=True)
        response.unlink(missing_ok=True)


def wait_status(run, deadline, predicate):
    while time.monotonic() < deadline:
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            break
        status = call(run, "status", min(remaining, 5))
        if not status["ok"]:
            return status
        result = predicate(status)
        if result is not None:
            return result
        time.sleep(.05)
    raise TimeoutError("completion not confirmed; inspect status, do not retry mutations automatically")


def wait_frame(run, deadline, expected=None):
    def check(status):
        if not status.get("active") or not status.get("paused"):
            raise RuntimeError("emulation stopped or resumed before frame completion")
        boundary = int(status["frame_boundary"])
        if expected is not None and boundary > expected:
            raise RuntimeError("frame boundary overshot; avoid concurrent control")
        if status.get("frame_waiting") and (expected is None or boundary == expected):
            return status
        return None
    return wait_status(run, deadline, check)


def pause(run, timeout):
    deadline = time.monotonic() + timeout
    result = call(run, "pause", timeout)
    if not result["ok"]:
        return result
    status = wait_frame(run, deadline)
    if not status["ok"]:
        return status
    return dict(result, completed=True, frame_boundary=status["frame_boundary"])


def advance(run, frames, timeout):
    if not 1 <= frames <= 300:
        raise ValueError("frames must be in 1..300")
    deadline = time.monotonic() + timeout
    result = wait_frame(run, deadline)
    if not result["ok"]:
        return result
    first = int(result["frame_boundary"])
    for index in range(frames):
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            raise TimeoutError("frame-step deadline exceeded")
        result = call(run, "advance", min(remaining, 5))
        if not result["ok"]:
            return dict(result, frames_completed=index)
        if int(result["frame_boundary"]) != first + index:
            raise RuntimeError("frame boundary changed unexpectedly; avoid concurrent control")
        status = wait_frame(run, deadline, first + index + 1)
        if not status["ok"]:
            return status
    return dict(result, completed=True, frames_completed=frames,
                frame_boundary=status["frame_boundary"])


def state_operation(run, command, slot, timeout):
    if command not in ("state-save", "state-load") or not 1 <= slot <= 10:
        raise ValueError("invalid state operation or slot")
    deadline = time.monotonic() + timeout
    result = call(run, command, min(timeout, 5), {"slot": slot})
    if not result["ok"]:
        return result
    ticket = result["state_id"]

    def check(status):
        state = status["state_request"]
        if state["id"] != ticket:
            raise RuntimeError("savestate request superseded; avoid concurrent control")
        if state["phase"] == "failed":
            return dict(result, ok=False, completed=False, error=state["error"])
        if state["phase"] == "completed":
            return dict(result, completed=True, slot=slot)
        if not status.get("active"):
            raise RuntimeError("emulation stopped before state operation completed")
        return None

    return wait_status(run, deadline, check)


def capture(run, screen, scale, timeout):
    if screen not in ("top", "bottom", "both") or not 1 <= scale <= 3:
        raise ValueError("invalid capture screen or scale")
    control = control_path(run)
    deadline = time.monotonic() + timeout
    result = call(run, "screenshot", timeout, {"screen": screen, "scale": scale})
    if not result["ok"]:
        return result
    name = result["id"] + ".capture.png"
    if result.get("capture") != name:
        raise ValueError("invalid capture filename")
    path = control / name
    failure = control / (result["id"] + ".capture-error")
    expected = ((320 if screen == "bottom" else 400) * scale,
                (480 if screen == "both" else 240) * scale)
    while time.monotonic() < deadline:
        if failure.is_file():
            raise RuntimeError(failure.read_text())
        if path.is_file():
            # QSaveFile publishes atomically; check PNG header and dimensions.
            with path.open("rb") as stream:
                header = stream.read(24)
            if (len(header) != 24 or header[:8] != b"\x89PNG\r\n\x1a\n"
                    or header[8:16] != b"\x00\x00\x00\rIHDR"
                    or struct.unpack(">II", header[16:24]) != expected):
                raise ValueError("invalid screenshot PNG or dimensions")
            result.update({"path": str(path), "width": expected[0],
                           "height": expected[1], "screen": screen, "scale": scale,
                           "completed": True})
            return result
        time.sleep(.05)
    raise TimeoutError("capture not completed; emulator may be paused, stalled or stopped")


def launch(args):
    seed = args.profile.resolve(strict=True)
    source = seed / "user"
    if not source.is_dir() or source.is_symlink():
        raise ValueError("profile must contain a real portable user directory")
    yw_qa.check_tree(source)
    relative = Path(args.game)
    if relative.is_absolute() or ".." in relative.parts or not (source / relative).is_file():
        raise ValueError("--game must be an existing path relative to profile/user")
    exe = args.exe.resolve(strict=True)
    if not exe.is_file() or not os.access(exe, os.X_OK):
        raise ValueError("executable is not runnable")
    fs = subprocess.check_output(["findmnt", "-n", "-o", "FSTYPE", "-T", str(seed.parent)],
                                 text=True).strip()
    if fs in ("tmpfs", "ramfs"):
        raise ValueError("RAM-backed QA profiles are unsupported")
    run = Path(tempfile.mkdtemp(prefix="azahar-qa-live-", dir=seed.parent))
    print(f"QA run: {run}", file=sys.stderr, flush=True)
    user = run / "user"
    subprocess.run(["cp", "-a", "--reflink=always", "--", str(source), str(user)], check=True)
    yw_qa.check_tree(user)
    yw_qa.configure(user)
    # Do not enable the legacy UDP memory RPC or GDB stub for live control.
    yw_qa.set_ini_section(user / "config" / "qt-config.ini", "Debugging", {
        "enable_rpc_server": "false", r"enable_rpc_server\default": "false",
        "use_gdbstub": "false", r"use_gdbstub\default": "false",
    })
    control = run / ".yw-qa-control"
    control.mkdir(mode=0o700)
    env = dict(os.environ, HOME=str(run), XDG_DATA_HOME=str(run / "xdg-data"),
               XDG_CONFIG_HOME=str(run / "xdg-config"), XDG_CACHE_HOME=str(run / "xdg-cache"),
               QT_QPA_PLATFORM=args.qt_platform, AZAHAR_YW_QA_CONTROL=str(control),
               AZAHAR_YW_QA_GPU_STATS="1")
    # Preserve X11 auth when HOME is redirected and no explicit XAUTHORITY is set.
    if "XAUTHORITY" not in env and (Path.home() / ".Xauthority").is_file():
        env["XAUTHORITY"] = str(Path.home() / ".Xauthority")
    with (run / "console.log").open("xb") as log:
        proc = subprocess.Popen([str(exe), "--windowed", str(user / relative)], cwd=run,
                                env=env, stdin=subprocess.DEVNULL, stdout=log,
                                stderr=subprocess.STDOUT, start_new_session=True)
    try:
        # A single status request stays pending until the frontend initializes.
        result = call(run, "status", args.timeout)
        if not result["ok"] or result.get("pid") != proc.pid or not result.get("active"):
            raise RuntimeError(f"live control startup failed: {result}")
        result["run_dir"] = str(run)
        return result
    except BaseException:
        # Only signal the child we launched, never a name or PID supplied by a user.
        if proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=10)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
        raise


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    start = sub.add_parser("start", help="reflink-clone a profile and launch a live instance")
    start.add_argument("--exe", type=Path, required=True)
    start.add_argument("--profile", type=Path, required=True)
    start.add_argument("--game", required=True)
    start.add_argument("--qt-platform", choices=["wayland", "xcb"], default="wayland")
    start.add_argument("--timeout", type=float, default=120)
    for name in COMMANDS:
        cmd = sub.add_parser(name)
        cmd.add_argument("--run", type=Path, required=True)
        cmd.add_argument("--timeout", type=float, default=30 if name == "advance" else
                         15 if name in ("quit", "stop") else 5)
        if name == "advance":
            cmd.add_argument("--frames", type=int, default=1)
    for name in ("state-save", "state-load"):
        cmd = sub.add_parser(name, help="perform a savestate operation and wait for completion")
        cmd.add_argument("--run", type=Path, required=True)
        cmd.add_argument("--slot", type=int, choices=range(1, 11), required=True)
        cmd.add_argument("--timeout", type=float, default=120)
    inp = sub.add_parser("input", help="queue a bounded pad/touch sample")
    inp.add_argument("--run", type=Path, required=True)
    inp.add_argument("--buttons", nargs="+", choices=BUTTONS, default=[])
    inp.add_argument("--circle", nargs=2, type=float, default=(0.0, 0.0), metavar=("X", "Y"))
    inp.add_argument("--touch", nargs=2, type=int, metavar=("X", "Y"))
    inp.add_argument("--polls", type=int, default=24)
    inp.add_argument("--timeout", type=float, default=5)
    screenshot = sub.add_parser("screenshot", help="capture game screens to a local PNG")
    screenshot.add_argument("--run", type=Path, required=True)
    screenshot.add_argument("--screen", choices=["top", "bottom", "both"], default="both")
    screenshot.add_argument("--scale", type=int, choices=range(1, 4), default=1)
    screenshot.add_argument("--timeout", type=float, default=15)
    telemetry = sub.add_parser("telemetry", help="collect cached performance samples as JSON")
    telemetry.add_argument("--run", type=Path, required=True)
    telemetry.add_argument("--samples", type=int, default=10)
    telemetry.add_argument("--interval", type=float, default=1.0)
    telemetry.add_argument("--timeout", type=float, default=5)
    telemetry.add_argument("--require-gpu", action="store_true", help="require surface cache telemetry")
    args = parser.parse_args()
    if not math.isfinite(args.timeout) or args.timeout <= 0:
        parser.error("timeout must be finite and positive")
    try:
        if args.command == "start":
            result = launch(args)
        elif args.command == "input":
            fields = input_payload(args.buttons, args.circle, args.touch, args.polls)
            result = call(args.run, "input", args.timeout, fields)
        elif args.command == "screenshot":
            result = capture(args.run, args.screen, args.scale, args.timeout)
        elif args.command == "pause":
            result = pause(args.run, args.timeout)
        elif args.command == "advance":
            result = advance(args.run, args.frames, args.timeout)
        elif args.command in ("state-save", "state-load"):
            result = state_operation(args.run, args.command, args.slot, args.timeout)
        elif args.command == "telemetry":
            if args.samples < 1 or args.samples > 3600 or not math.isfinite(args.interval) or args.interval < 1:
                raise ValueError("use 1..3600 samples and an interval of at least one second")
            samples = []
            for index in range(args.samples):
                sample = call(args.run, "status", args.timeout)
                if not sample["ok"] or not sample.get("active") or "telemetry" not in sample:
                    raise RuntimeError("active game telemetry unavailable")
                sample["monotonic_seconds"] = time.monotonic()
                if "surface_cache" in sample:
                    sample["surface_cache"] = yw_qa.normalize_surface_cache(sample["surface_cache"])
                elif args.require_gpu:
                    raise RuntimeError("surface cache telemetry unavailable")
                samples.append(sample)
                if index + 1 < args.samples:
                    time.sleep(args.interval)
            result = {"ok": True, "samples": samples}
            if all("surface_cache" in s for s in samples):
                try:
                    # Validate every transition, not only first/last.
                    for previous, current in zip(samples, samples[1:]):
                        yw_qa.surface_delta(previous["surface_cache"], current["surface_cache"])
                    result["surface_cache_interval"] = yw_qa.surface_delta(
                        samples[0]["surface_cache"], samples[-1]["surface_cache"])
                except ValueError as error:
                    result.update(ok=False, error=str(error))
        else:
            result = call(args.run, args.command, args.timeout)
        print(json.dumps(result, indent=2, allow_nan=False))
        return 0 if result["ok"] else 1
    except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError) as error:
        print(json.dumps({"ok": False, "error": str(error)}))
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
