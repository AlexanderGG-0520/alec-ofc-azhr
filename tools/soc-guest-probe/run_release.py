#!/usr/bin/env python3
"""Run the real release emulator and guest probe against isolated loopback endpoints."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import socket
import subprocess
import sys
import threading
import time
import urllib.request
import zipfile

RELEASE = "https://github.com/AlexanderGG-0520/alec-ofc-azhr/releases/download/yw-v0.6.1/"
WINDOWS = os.name == "nt"
PROFILES = {
    "baseline": (0.0,) * 5,
    # None deliberately withholds the reply until the guest closes the socket.
    "mixed": (0.0, 0.25, 1.5, None, 0.0),
}


def download(name, target):
    with urllib.request.urlopen(RELEASE + name, timeout=90) as response, target.open("wb") as out:
        shutil.copyfileobj(response, out)


def prepare(root):
    asset = ("azahar-yw-v0.6.1-windows-msys2.zip" if WINDOWS else
             "azahar-yw-v0.6.1-linux-appimage.AppImage")
    archive = root / asset
    checksums = root / "SHA256SUMS.txt"
    download("SHA256SUMS.txt", checksums)
    matches = [line.split()[0] for line in checksums.read_text().splitlines()
               if len(line.split()) >= 2 and line.split()[-1].lstrip("*") == asset]
    if len(matches) != 1:
        raise RuntimeError("Release checksum missing or ambiguous")
    download(asset, archive)
    with archive.open("rb") as f:
        actual = hashlib.file_digest(f, "sha256").hexdigest()
    if actual.lower() != matches[0].lower():
        raise RuntimeError("Release checksum mismatch")
    print(f"Verified {asset}: {actual}", flush=True)
    if WINDOWS:
        with zipfile.ZipFile(archive) as z:
            z.extractall(root / "emulator")
        matches = [p for p in (root / "emulator").rglob("*.exe")
                   if p.name.lower() in {"azahar.exe", "azahar-qt.exe", "citra-qt.exe"}]
        if len(matches) != 1:
            raise RuntimeError(f"Expected one GUI executable, found {matches}")
        return matches[0], matches[0].parent
    archive.chmod(0o755)
    # Let the AppImage runtime provide APPDIR, APPIMAGE and its normal startup environment.
    # Extract-and-run avoids requiring FUSE on hosted runners.
    return archive, root


def serve(listener, stop, observations, delays):
    listener.settimeout(0.25)
    while not stop.is_set():
        try:
            peer, _ = listener.accept()
        except socket.timeout:
            continue
        with peer:
            index = len(observations)
            delay = delays[index] if index < len(delays) else 0.0
            record = {"iteration": index + 1, "delay_seconds": delay,
                      "request_ok": False, "echo_sent": False, "peer_closed": False}
            observations.append(record)
            peer.settimeout(2)
            try:
                data = peer.recv(1)
                record["request_ok"] = data == b"P"
                if not record["request_ok"]:
                    continue
                started = time.monotonic()
                if delay is None:
                    # Keep the connection open beyond the guest's 4 s read poll.
                    # Never send a byte or close it early to simulate an EOF.
                    peer.settimeout(12)
                    record["peer_closed"] = peer.recv(1) == b""
                elif not stop.wait(delay):
                    peer.sendall(data)
                    record["echo_sent"] = True
                record["elapsed_seconds"] = round(time.monotonic() - started, 3)
            except OSError as exc:
                record["host_error"] = str(exc)


def serve_extended(listener, stop, observed):
    """Independent per-peer workers; the A and B sockets are live concurrently."""
    listener.settimeout(0.25)
    workers = []

    def handle(peer):
        with peer:
            peer.settimeout(10)
            try:
                command = peer.recv(1)
                if command not in (b"A", b"B", b"X", b"R"):
                    return
                key = command.decode("ascii")
                row = {"command": key, "echo": False, "eof_sent": False}
                observed.append(row)
                if command == b"X":
                    peer.shutdown(socket.SHUT_WR)
                    row["eof_sent"] = True
                else:
                    if command == b"A" and stop.wait(0.4):
                        return
                    peer.sendall(command)
                    row["echo"] = True
                row["guest_closed"] = peer.recv(1) == b""
            except OSError as exc:
                if "row" in locals():
                    row["error"] = str(exc)

    while not stop.is_set():
        try:
            peer, _ = listener.accept()
        except socket.timeout:
            continue
        worker = threading.Thread(target=handle, args=(peer,), daemon=True)
        worker.start()
        workers.append(worker)
    for worker in workers:
        worker.join(timeout=2)


def check_extended(text, observed):
    patterns = {
        "dns": r"^extended dns_result=0 loopback=1$",
        "parallel": r"^extended parallel=1 received_mask=3$",
        "eof": r"^extended eof=1 recv=0 errno=0$",
        "recovery": r"^extended recovery=1$",
    }
    results = {name: bool(re.search(pattern, text, re.M))
               for name, pattern in patterns.items()}
    rows = {row["command"]: row for row in observed}
    host_ok = (len(observed) == 4 and set(rows) == {"A", "B", "X", "R"}
               and all(rows[k]["echo"] for k in ("A", "B", "R"))
               and rows["X"]["eof_sent"])
    # Local DNS can differ from real DNS; report it independently.
    return {"checks": results, "host": observed,
            "passed": host_ok and all(results.values())}


def check_guest(text, observations, delays):
    # Do not assume the physical 3DS SO_ERROR ABI; retain the exact guest values.
    matches = re.findall(r"^(refused|echo) #(\d+) connect=(-?\d+) errno=(\d+) "
                         r"poll=(-?\d+) poll_errno=(\d+) revents=0x([0-9a-f]+)\s*\n"
                         r"\s*getsockopt=(-?\d+) errno=(\d+) SO_ERROR=(-?\d+) optlen=(\d+)",
                         text, re.M | re.I)
    records = [dict(scenario=m[0], iteration=int(m[1]), connect=int(m[2]),
                    connect_errno=int(m[3]), poll=int(m[4]), poll_errno=int(m[5]),
                    revents=m[6], getsockopt=int(m[7]), getsockopt_errno=int(m[8]),
                    so_error=int(m[9]), optlen=int(m[10])) for m in matches]
    refused = [r for r in records if r["scenario"] == "refused"]
    echo = [r for r in records if r["scenario"] == "echo"]
    complete = len(refused) == len(echo) == 5 and all(
        {r["iteration"] for r in group} == set(range(1, 6)) for group in (refused, echo))
    # A refused socket must not be reported as a completed successful connection.
    # Poll timeout or an unrelated error is inconclusive, not a passing refusal.
    refusal_observed = len(refused) == 5 and all(
        (r["connect"] < 0 and r["poll"] == -2 and r["connect_errno"] != 0)
        or (r["poll"] > 0 and r["getsockopt"] == 0 and r["so_error"] != 0)
        for r in refused)
    # Match each read result to its preceding echo attempt; aggregate counts alone
    # could accidentally pass if a later socket received the wrong response.
    exchanges = {}
    for m in re.finditer(r"^echo #(\d+) [^\n]+\n\s*getsockopt=[^\n]+\n"
                         r"\s*send=(-?\d+) errno=(\d+) read_poll=(-?\d+) "
                         r"errno=(\d+) revents=0x([0-9a-f]+)\n"
                         r"\s*recv=(-?\d+) errno=(\d+) echo_ok=(\d+)",
                         text, re.M | re.I):
        exchanges[int(m[1])] = dict(send=int(m[2]), send_errno=int(m[3]),
                                     read_poll=int(m[4]), read_errno=int(m[5]),
                                     read_revents=m[6], recv=int(m[7]),
                                     recv_errno=int(m[8]), echo_ok=int(m[9]))
    cases = []
    for i, delay in enumerate(delays, 1):
        guest = exchanges.get(i, {})
        host = observations[i - 1] if i <= len(observations) else {}
        common = guest.get("send") == 1 and host.get("request_ok") is True
        if delay is None:
            ok = (common and guest.get("read_poll") == 0 and
                  guest.get("recv") == -2 and guest.get("echo_ok") == 0 and
                  host.get("echo_sent") is False and host.get("peer_closed") is True)
        else:
            ok = (common and guest.get("read_poll", 0) > 0 and
                  guest.get("recv") == 1 and guest.get("echo_ok") == 1 and
                  host.get("echo_sent") is True)
        cases.append({"iteration": i, "delay_seconds": delay, "guest": guest,
                      "host": host, "passed": bool(ok)})
    echo_ok = (len(observations) == len(delays) and all(r["passed"] for r in cases)
               and all(r["poll"] > 0 and r["getsockopt"] == 0 and r["so_error"] == 0 for r in echo))
    return {"records": records, "response_cases": cases, "complete": complete,
            "refusal_observed": refusal_observed, "echo_ok": echo_ok,
            "passed": complete and refusal_observed and echo_ok}


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--guest", type=Path, required=True)
    p.add_argument("--work", type=Path, required=True)
    p.add_argument("--out", type=Path, required=True)
    p.add_argument("--timeout", type=int, default=150)
    p.add_argument("--response-profile", choices=PROFILES, default="baseline")
    p.add_argument("--extended", action="store_true")
    a = p.parse_args()
    root, out, guest = a.work.resolve(), a.out.resolve(), a.guest.resolve()
    root.mkdir(parents=True, exist_ok=False)
    out.mkdir(parents=True, exist_ok=True)
    if not guest.is_file():
        raise FileNotFoundError(guest)
    exe, cwd = prepare(root)
    user = cwd / "user"
    sdmc = user / "sdmc"
    sdmc.mkdir(parents=True)
    (user / "config").mkdir()
    (user / "config" / "qt-config.ini").write_text(
        "[Renderer]\ngraphics_api=0\n"
        "[System]\nlle_applets=false\nenable_required_online_lle_modules=false\n"
        "plugin_loader_enabled=false\nallow_plugin_loader=false\n"
        "level256_compatibility_enabled=false\n"
        "[UI]\nfirst_start=false\ncheck_for_update_on_start=false\n"
        "pause_when_in_background=false\nconfirm_before_closing=false\n",
        encoding="utf-8")
    stop = threading.Event()
    observations = []
    extended_observations = []
    delays = PROFILES[a.response_profile]
    log = sdmc / "soc-guest-probe.log"
    guest_text = ""
    with socket.socket() as refused, socket.socket() as echo, socket.socket() as extended_listener:
        refused.bind(("127.0.0.1", 0))
        echo.bind(("127.0.0.1", 0))
        echo.listen(8)
        extended_listener.bind(("127.0.0.1", 0))
        extended_listener.listen(8)
        extra_port = f" {extended_listener.getsockname()[1]}" if a.extended else ""
        (sdmc / "soc-probe.cfg").write_text(
            f"127.0.0.1 {refused.getsockname()[1]} {echo.getsockname()[1]}{extra_port}\n",
            encoding="ascii")
        worker = threading.Thread(target=serve, args=(echo, stop, observations, delays), daemon=True)
        worker.start()
        extended_worker = threading.Thread(target=serve_extended,
                                           args=(extended_listener, stop, extended_observations),
                                           daemon=True)
        if a.extended:
            extended_worker.start()
        env = os.environ.copy()
        if not WINDOWS:
            # Some AppImage launchers change the working directory. Preserve an isolated
            # fallback XDG tree pointing at the same portable configuration and SD root.
            for key, subdir, target in (
                ("XDG_DATA_HOME", "xdg-data", user),
                ("XDG_CONFIG_HOME", "xdg-config", user / "config"),
                ("XDG_CACHE_HOME", "xdg-cache", user / "cache"),
            ):
                target.mkdir(exist_ok=True)
                folder = root / subdir
                folder.mkdir()
                (folder / "azahar-emu").symlink_to(target, target_is_directory=True)
                env[key] = str(folder)
            # The bundled LibreSSL cannot parse the runner's OpenSSL 3 configuration.
            # This probe uses only local TCP, not TLS. Do not modify system config.
            tls_config = root / "libressl-probe.cnf"
            tls_config.write_text("# isolated loopback probe configuration\n", encoding="ascii")
            env.update(QT_QPA_PLATFORM="xcb", LIBGL_ALWAYS_SOFTWARE="1",
                       APPIMAGE_EXTRACT_AND_RUN="1", OPENSSL_CONF=str(tls_config))
        proc = None
        try:
            with (out / "emulator-console.txt").open("wb") as console:
                proc = subprocess.Popen([str(exe), str(guest)], cwd=cwd, env=env,
                                        stdout=console, stderr=subprocess.STDOUT)
                deadline = time.monotonic() + a.timeout
                while time.monotonic() < deadline:
                    if log.exists():
                        guest_text = log.read_text(encoding="utf-8", errors="replace")
                        if "Finished. START to exit." in guest_text:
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
            stop.set()
            worker.join(timeout=4)
            if a.extended:
                extended_worker.join(timeout=10)
            if log.exists():
                guest_text = log.read_text(encoding="utf-8", errors="replace")
            (out / "soc-guest-probe.log").write_text(guest_text, encoding="utf-8")
            for p in (user / "log").glob("*.txt"):
                shutil.copyfile(p, out / p.name)
    result = check_guest(guest_text, observations, delays)
    result["response_profile"] = a.response_profile
    if a.extended:
        result["extended"] = check_extended(guest_text, extended_observations)
        result["passed"] = result["passed"] and result["extended"]["passed"]
    result["emulator_exit_code"] = proc.returncode if proc is not None else None
    if not result["complete"]:
        print("Guest did not complete; emulator console tail:", flush=True)
        console_path = out / "emulator-console.txt"
        if console_path.exists():
            print(console_path.read_text(encoding="utf-8", errors="replace")[-12000:])
        for logfile in (user / "log").glob("*.txt"):
            print(f"{logfile.name} tail:", flush=True)
            print(logfile.read_text(encoding="utf-8", errors="replace")[-12000:])
    result["finished"] = "Finished. START to exit." in guest_text
    result["passed"] = result["passed"] and result["finished"]
    (out / "result.json").write_text(json.dumps(result, indent=2), encoding="utf-8")
    print(json.dumps(result, indent=2))
    return int(not result["passed"])


if __name__ == "__main__":
    sys.exit(main())
