#!/usr/bin/env python3
"""Host TCP baseline for Azahar SOC diagnostics (no emulator or external servers).

Run: python tools/soc_connection_probe.py --iterations 100
Windows uses native WSAPoll; POSIX uses poll. Results are host observations,
not a test of the SOC IPC implementation or of the Level256 protocol.
"""
import argparse
import collections
import ctypes
import errno
import json
import os
import select
import socket
import sys

WINDOWS = os.name == "nt"
if WINDOWS:
    class WSAPOLLFD(ctypes.Structure):
        _fields_ = [("fd", ctypes.c_size_t), ("events", ctypes.c_short),
                    ("revents", ctypes.c_short)]

    ws2 = ctypes.WinDLL("ws2_32")
    ws2.WSAPoll.argtypes = [ctypes.POINTER(WSAPOLLFD), ctypes.c_ulong, ctypes.c_int]
    ws2.WSAPoll.restype = ctypes.c_int
    ws2.WSAGetLastError.restype = ctypes.c_int
    WRITE, ERROR, HANGUP, INVALID = 0x10, 0x01, 0x02, 0x04
    PENDING = {10035, 10036, 10037}
    REFUSED = 10061
else:
    WRITE, ERROR, HANGUP, INVALID = (select.POLLWRNORM, select.POLLERR,
                                      select.POLLHUP, select.POLLNVAL)
    PENDING = {errno.EINPROGRESS, errno.EWOULDBLOCK, errno.EALREADY}
    REFUSED = errno.ECONNREFUSED


def poll_write(sock, timeout_ms):
    if WINDOWS:
        fd = WSAPOLLFD(sock.fileno(), WRITE, 0)
        ret = ws2.WSAPoll(ctypes.byref(fd), 1, timeout_ms)
        if ret < 0:
            raise OSError(ws2.WSAGetLastError(), "WSAPoll")
        return ret, fd.revents & 0xffff
    poller = select.poll()
    poller.register(sock, WRITE)
    events = poller.poll(timeout_ms)
    return len(events), events[0][1] if events else 0


def attempt(server, scenario, timeout_ms):
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as client:
        client.setblocking(False)
        initial = client.connect_ex(server.getsockname())
        if initial in PENDING or initial == 0:
            poll_count, flags = poll_write(client, timeout_ms)
            # SO_ERROR is destructive: only query once, following readiness.
            completion = (client.getsockopt(socket.SOL_SOCKET, socket.SO_ERROR)
                          if poll_count else None)
        else:
            poll_count, flags, completion = 0, 0, None

        connected = (initial == 0 or initial in PENDING) and (
            poll_count > 0 and completion == 0 and bool(flags & WRITE)
            and not bool(flags & (ERROR | HANGUP | INVALID)))
        refused = initial == REFUSED or completion == REFUSED
        exchange_ok = False
        if connected and scenario == "recovery":
            client.settimeout(timeout_ms / 1000)
            server.settimeout(timeout_ms / 1000)
            with server.accept()[0] as peer:
                peer.settimeout(timeout_ms / 1000)
                client.sendall(b"probe")
                received = bytearray()
                while len(received) < 5:
                    chunk = peer.recv(5 - len(received))
                    if not chunk:
                        break
                    received.extend(chunk)
                peer.sendall(received)
                reply = bytearray()
                while len(reply) < 5:
                    chunk = client.recv(5 - len(reply))
                    if not chunk:
                        break
                    reply.extend(chunk)
                exchange_ok = received == reply == b"probe"
        ok = refused if scenario == "refused" else connected and exchange_ok
        return (scenario, initial, poll_count, flags, completion, exchange_ok, ok)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--iterations", type=int, default=10)
    parser.add_argument("--timeout-ms", type=int, default=4000)
    args = parser.parse_args()
    if args.iterations <= 0 or args.timeout_ms <= 0:
        parser.error("iterations and timeout must be positive")
    counts = collections.Counter()
    for _ in range(args.iterations):
        # Hold the port bound but not listening to avoid a port-allocation race.
        # Then enable listening on that same endpoint to test recovery.
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as server:
            server.bind(("127.0.0.1", 0))
            counts[attempt(server, "refused", args.timeout_ms)] += 1
            server.listen(1)
            counts[attempt(server, "recovery", args.timeout_ms)] += 1

    fields = ("scenario", "connect_error", "poll_count", "host_revents",
              "so_error", "exchange_ok", "expected")
    rows = [dict(zip(fields, key), count=count) for key, count in counts.items()]
    print(json.dumps({"platform": sys.platform, "iterations": args.iterations,
                      "results": rows}, indent=2))
    return int(not all(row["expected"] for row in rows))


if __name__ == "__main__":
    sys.exit(main())
