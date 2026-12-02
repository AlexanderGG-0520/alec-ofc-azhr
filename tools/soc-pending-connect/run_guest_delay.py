"""Run the existing v0.6.1 Windows release and pending-connect 3DSX under net delay."""
import argparse
import importlib.util
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time
import zipfile

from windows_delay import run_delayed

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("release_runner",
    HERE.parent / "soc-guest-probe" / "run_release.py")
release = importlib.util.module_from_spec(spec)
spec.loader.exec_module(release)


def check_guest(text):
    # Both connect and getsockopt print an errno field. Match explicitly.
    fields = re.compile(
        r"^mode=(early|wait) iteration=(\d+) connect=(-?\d+) errno=(\d+) "
        r"connect_ms=(\d+) poll=(-?\d+) poll_errno=(\d+) revents=0x([0-9a-f]+) "
        r"poll_ms=(\d+) getsockopt=(-?\d+) errno=(\d+) SO_ERROR=(-?\d+) "
        r"so_ms=(\d+) blocking=(-?\d+) blocking_errno=(\d+) send=(-?\d+) "
        r"send_errno=(\d+) send_begin_ms=(\d+) send_end_ms=(\d+)$", re.M | re.I)
    names = ("mode", "iteration", "connect", "connect_errno", "connect_ms",
             "poll", "poll_errno", "revents", "poll_ms", "getsockopt",
             "getsockopt_errno", "so_error", "so_ms", "blocking",
             "blocking_errno", "send", "send_errno", "send_begin_ms", "send_end_ms")
    rows = []
    echoes = {(m[1], int(m[2])): int(m[3]) for m in re.finditer(
        r"^mode=(early|wait) iteration=(\d+) echo_ok=(\d+)$", text, re.M)}
    for m in fields.finditer(text):
        row = {k: v if k == "mode" else int(v, 16 if k == "revents" else 10)
               for k, v in zip(names, m.groups())}
        row["echo_ok"] = echoes.get((row["mode"], row["iteration"]))
        rows.append(row)
    early = [r for r in rows if r["mode"] == "early"]
    wait = [r for r in rows if r["mode"] == "wait"]
    expected = {(mode, i) for mode in ("early", "wait") for i in range(1, 6)}
    complete = (len(rows) == 10 and set((r["mode"], r["iteration"]) for r in rows) == expected
                and set(echoes) == expected and "Finished" in text.splitlines())
    def pending_ok(r):
        return (r["connect"] == -1 and r["connect_errno"] == 119
                and r["getsockopt"] == 0 and r["so_error"] == 0
                and r["blocking"] == 0)
    controls = complete and all(pending_ok(r) and r["poll"] > 0
        and r["poll_ms"] >= 100 and r["send"] == 82 and r["echo_ok"] == 1 for r in wait)
    early_sequence = complete and all(pending_ok(r) and r["poll"] == -2
        and r["send_begin_ms"] < 100 for r in early)
    # Preserve guest errno as observed; do not silently assume a host errno ABI.
    failures = [r["send_errno"] for r in early if r["send"] == -1 and r["send_errno"] != 0]
    return {"records": rows, "complete": complete, "controls_ok": controls,
            "early_sequence_ok": early_sequence, "early_send_errors": failures,
            "early_echo_ok": sum(r["echo_ok"] == 1 for r in early),
            "all_early_failed_same_errno": len(failures) == 5 and len(set(failures)) == 1,
            "valid_experiment": controls and early_sequence}


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--dll", required=True)
    p.add_argument("--guest", type=Path, required=True)
    p.add_argument("--work", type=Path, required=True)
    p.add_argument("--out", type=Path, required=True)
    p.add_argument("--candidate-zip", type=Path)
    p.add_argument("--expect-fixed", action="store_true")
    a = p.parse_args()
    root, out, guest = a.work.resolve(), a.out.resolve(), a.guest.resolve()
    root.mkdir(parents=True, exist_ok=False)
    out.mkdir(parents=True, exist_ok=True)
    if not guest.is_file():
        raise FileNotFoundError(guest)
    if a.candidate_zip:
        with zipfile.ZipFile(a.candidate_zip.resolve()) as z:
            z.extractall(root / 'emulator')
        exes = [x for x in (root / 'emulator').rglob('*.exe')
                if x.name.lower() in {'azahar.exe', 'azahar-qt.exe', 'citra-qt.exe'}]
        if len(exes) != 1:
            raise RuntimeError(f'Expected one GUI executable, found {exes}')
        exe, cwd = exes[0], exes[0].parent
    else:
        exe, cwd = release.prepare(root)
    user = cwd / "user"
    sd = user / "sdmc"
    sd.mkdir(parents=True)
    (user / "config").mkdir()
    (user / "config" / "qt-config.ini").write_text(
        "[Renderer]\ngraphics_api=0\n"
        "[System]\nlle_applets=false\nenable_required_online_lle_modules=false\n"
        "plugin_loader_enabled=false\nallow_plugin_loader=false\n"
        "level256_compatibility_enabled=false\n"
        "[UI]\nfirst_start=false\ncheck_for_update_on_start=false\n"
        "pause_when_in_background=false\nconfirm_before_closing=false\n", encoding="utf-8")

    def trial(port):
        (sd / "soc-pending.cfg").write_text(f"127.0.0.1 {port}\n", encoding="ascii")
        log = sd / "soc-pending.log"
        proc = None
        text = ""
        try:
            with (out / "emulator-console.txt").open("wb") as console:
                proc = subprocess.Popen([str(exe), str(guest)], cwd=cwd,
                    stdout=console, stderr=subprocess.STDOUT, env=os.environ.copy())
                deadline = time.monotonic() + 150
                while time.monotonic() < deadline:
                    if log.exists():
                        text = log.read_text(encoding="utf-8", errors="replace")
                        if "Finished" in text.splitlines():
                            break
                    if proc.poll() is not None:
                        break
                    time.sleep(0.25)
        finally:
            if proc is not None and proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait(timeout=10)
            if log.exists():
                text = log.read_text(encoding="utf-8", errors="replace")
            (out / "soc-pending.log").write_text(text, encoding="utf-8")
            for file in (user / "log").glob("*.txt"):
                shutil.copyfile(file, out / file.name)
        result = check_guest(text)
        early = [r for r in result['records'] if r['mode'] == 'early']
        result['candidate_expected'] = a.expect_fixed
        result['candidate_fixed'] = bool(result['valid_experiment'] and len(early) == 5 and
            all(r['send'] == 82 and r['echo_ok'] == 1 and r['send_end_ms'] >= 100 for r in early))
        (out / "result.json").write_text(json.dumps(result, indent=2), encoding="utf-8")
        print(text, flush=True)
        print(json.dumps(result), flush=True)
        if not result["complete"]:
            print((out / "emulator-console.txt").read_text(errors="replace")[-8000:], flush=True)
        return int(not (result["valid_experiment"] and
                        (not a.expect_fixed or result["candidate_fixed"])))

    return run_delayed(a.dll, trial)


if __name__ == "__main__":
    sys.exit(main())
