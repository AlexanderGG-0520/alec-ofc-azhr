"""Isolated CI only: delay SYN-ACKs for one synthetic localhost listener."""
import ctypes as C
from ctypes import wintypes as W
import importlib.util
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import threading
import time

if os.name != "nt":
    raise SystemExit("Windows only")

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("probe", HERE / "probe.py")
probe = importlib.util.module_from_spec(spec)
spec.loader.exec_module(probe)

def run_delayed(dll_path, trial):
    dll_path = Path(dll_path).resolve()
    if dll_path.name != "WinDivert.dll":
        raise ValueError("expected WinDivert.dll")
    with os.add_dll_directory(str(dll_path.parent)):
        lib = C.WinDLL(str(dll_path), use_last_error=True)
    lib.WinDivertOpen.argtypes = [C.c_char_p, C.c_int, C.c_int16, C.c_uint64]
    lib.WinDivertOpen.restype = W.HANDLE
    lib.WinDivertRecv.argtypes = [W.HANDLE, C.c_void_p, W.UINT, C.POINTER(W.UINT), C.c_void_p]
    lib.WinDivertRecv.restype = W.BOOL
    lib.WinDivertSend.argtypes = [W.HANDLE, C.c_void_p, W.UINT, C.POINTER(W.UINT), C.c_void_p]
    lib.WinDivertSend.restype = W.BOOL
    lib.WinDivertShutdown.argtypes = [W.HANDLE, C.c_int]
    lib.WinDivertShutdown.restype = W.BOOL
    lib.WinDivertClose.argtypes = [W.HANDLE]
    lib.WinDivertClose.restype = W.BOOL

    stop = threading.Event()
    errors = []
    delays = []
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as listener:
        listener.bind(("127.0.0.1", 0))
        listener.listen(32)
        port = listener.getsockname()[1]
        # Only server-to-client SYN-ACK on this one loopback endpoint.
        filt = (f"loopback and ip.SrcAddr == 127.0.0.1 and ip.DstAddr == 127.0.0.1 "
                f"and tcp.SrcPort == {port} and tcp.Syn and tcp.Ack").encode("ascii")
        handle = lib.WinDivertOpen(filt, 0, 0, 0)
        if handle in (None, C.c_void_p(-1).value):
            raise C.WinError(C.get_last_error())

        def divert():
            packet = C.create_string_buffer(65535)
            # WINDIVERT_ADDRESS v2.2: 80 bytes, aligned to 8.
            addr = (C.c_uint64 * 10)()
            length = W.UINT()
            sent = W.UINT()
            while not stop.is_set():
                if not lib.WinDivertRecv(handle, packet, len(packet), C.byref(length), addr):
                    if not stop.is_set():
                        errors.append(f"recv: {C.get_last_error()}")
                    return
                start = time.perf_counter()
                stop.wait(0.5)
                if not lib.WinDivertSend(handle, packet, length.value, C.byref(sent), addr):
                    errors.append(f"send: {C.get_last_error()}")
                    return
                if sent.value != length.value:
                    errors.append("short reinjection")
                    return
                delays.append(round((time.perf_counter() - start) * 1000, 3))

        network = threading.Thread(target=divert, daemon=True)
        server = threading.Thread(target=probe.serve, args=(listener, stop), daemon=True)
        network.start()
        server.start()
        try:
            # Native probe does not assert that early send must fail.
            # Its delay and echo controls must pass, otherwise inconclusive.
            rc = trial(port)
        finally:
            stop.set()
            lib.WinDivertShutdown(handle, 0)  # stop receiving, unblock worker
            network.join(timeout=5)
            lib.WinDivertClose(handle)
            server.join(timeout=2)
        print(json.dumps({"packet_delay_ms": delays, "driver_errors": errors,
                          "filter": filt.decode(), "probe_rc": rc}), flush=True)
        return int(rc != 0 or bool(errors) or len(delays) < 10 or min(delays) < 100)

if __name__ == "__main__":
    sys.exit(run_delayed(sys.argv[1], lambda port: probe.run("127.0.0.1", port, 5, 100, False)))
