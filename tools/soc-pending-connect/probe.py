#!/usr/bin/env python3
"""Reproduce the observed SOC call sequence without Level256 or real credentials."""
import argparse
import errno
import json
import select
import socket
import subprocess
import sys
import threading
import time

PAYLOAD = bytes(range(82))
PENDING = {errno.EINPROGRESS, errno.EWOULDBLOCK, errno.EALREADY, 10035, 10036, 10037}


def error_number(exc):
    return getattr(exc, "winerror", None) or exc.errno


def elapsed(start):
    return round((time.monotonic() - start) * 1000, 3)


def attempt(address, port, mode):
    result = {"mode": mode, "connect_error": None, "so_error": None, "sent": None,
              "send_error": None, "echo_ok": False, "ready": None}
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.setblocking(False)
        start = time.monotonic()
        cr = s.connect_ex((address, port))
        result.update(connect_error=cr, connect_return_ms=elapsed(start))
        if cr != 0 and cr not in PENDING:
            return result
        if mode == "wait":
            _, ready, exceptional = select.select([], [s], [s], 4.0)
            result.update(ready=bool(ready or exceptional), ready_ms=elapsed(start))
            if not result["ready"]:
                return result
        # Original sequence: no select/poll before SO_ERROR or the first send.
        # SO_ERROR is read-and-clear. Capture it exactly once.
        result["so_error"] = s.getsockopt(socket.SOL_SOCKET, socket.SO_ERROR)
        result["so_error_ms"] = elapsed(start)
        if result["so_error"] != 0:
            return result
        s.setblocking(True)
        result["send_begin_ms"] = elapsed(start)
        try:
            result["sent"] = s.send(PAYLOAD)
        except OSError as exc:
            result["send_error"] = error_number(exc)
        result["send_end_ms"] = elapsed(start)
        if result["sent"] == len(PAYLOAD):
            s.settimeout(5.0)  # only after the observed sequence
            received = bytearray()
            try:
                while len(received) < len(PAYLOAD):
                    part = s.recv(len(PAYLOAD) - len(received))
                    if not part:
                        break
                    received.extend(part)
                result["echo_ok"] = received == PAYLOAD
            except OSError as exc:
                result["recv_error"] = error_number(exc)
    return result


def serve(listener, stop):
    listener.settimeout(0.25)
    workers = []

    def peer(conn):
        with conn:
            conn.settimeout(6)
            received = bytearray()
            try:
                while len(received) < len(PAYLOAD):
                    part = conn.recv(len(PAYLOAD) - len(received))
                    if not part:
                        return
                    received.extend(part)
                if received == PAYLOAD:
                    conn.sendall(received)
            except OSError:
                pass

    while not stop.is_set():
        try:
            conn, _ = listener.accept()
        except socket.timeout:
            continue
        worker = threading.Thread(target=peer, args=(conn,), daemon=True)
        worker.start()
        workers.append(worker)
        workers = [w for w in workers if w.is_alive()]
    for worker in workers:
        worker.join(timeout=0.2)


def run(address, port, iterations, min_delay, require_reproduction):
    rows = []
    for i in range(iterations):
        for mode in ("early", "wait"):
            cmd = [sys.executable, __file__, "--worker", mode, "--address", address,
                   "--port", str(port)]
            try:
                p = subprocess.run(cmd, capture_output=True, text=True, timeout=12, check=True)
                row = json.loads(p.stdout)
            except subprocess.TimeoutExpired:
                row = {"mode": mode, "worker_timeout": True}
            row["iteration"] = i + 1
            rows.append(row)
            print(json.dumps(row), flush=True)
    controls = [r for r in rows if r["mode"] == "wait"]
    early = [r for r in rows if r["mode"] == "early"]
    control_ok = all(r.get("sent") == 82 and r.get("echo_ok") for r in controls)
    delay_confirmed = min_delay == 0 or (
        all(r.get("connect_error") in PENDING and r.get("ready_ms", 0) >= min_delay
            for r in controls)
        and all(r.get("connect_error") in PENDING and r.get("so_error") == 0
                and r.get("send_begin_ms", float("inf")) < min_delay for r in early))
    not_connected = [r for r in early if r.get("send_error") in {errno.ENOTCONN, 10057}]
    print(json.dumps({"summary": {"iterations_per_mode": iterations,
                                 "control_ok": control_ok,
                                 "delay_confirmed": delay_confirmed,
                                 "early_enotconn": len(not_connected),
                                 "early_echo_ok": sum(r.get("echo_ok", False) for r in early),
                                 "early_worker_timeouts": sum(r.get("worker_timeout", False) for r in early),
                                 "reproduction_required": require_reproduction}}), flush=True)
    return int(not (control_ok and delay_confirmed and
                    (not require_reproduction or len(not_connected) == iterations)))


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--address", default="127.0.0.1", help="Trusted test endpoint IPv4")
    p.add_argument("--port", type=int, default=0)
    p.add_argument("--bind", default="127.0.0.1")
    p.add_argument("--serve", action="store_true")
    p.add_argument("--worker", choices=("early", "wait"))
    p.add_argument("--iterations", type=int, default=5)
    p.add_argument("--min-delay-ms", type=float, default=0)
    p.add_argument("--require-reproduction", action="store_true")
    a = p.parse_args()
    if a.worker:
        print(json.dumps(attempt(a.address, a.port, a.worker)))
        return 0
    if a.iterations < 1 or a.min_delay_ms < 0:
        p.error("invalid iteration count or delay")
    if a.port and not a.serve:
        return run(a.address, a.port, a.iterations, a.min_delay_ms, a.require_reproduction)
    stop = threading.Event()
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as listener:
        listener.bind((a.bind, a.port))
        listener.listen(32)
        port = listener.getsockname()[1]
        if a.serve:
            print(f"Test listener {a.bind}:{port}. Ctrl+C to stop.", flush=True)
            try:
                serve(listener, stop)
            except KeyboardInterrupt:
                stop.set()
            return 0
        thread = threading.Thread(target=serve, args=(listener, stop), daemon=True)
        thread.start()
        try:
            return run(a.address, port, a.iterations, a.min_delay_ms, a.require_reproduction)
        finally:
            stop.set()
            thread.join(timeout=2)


if __name__ == "__main__":
    sys.exit(main())
