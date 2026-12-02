#!/usr/bin/env python3
"""Controlled local endpoints for the 3DS guest probe. No external services."""
import argparse
import ipaddress
import pathlib
import socket


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--bind", default="127.0.0.1")
    p.add_argument("--guest-address", default="127.0.0.1")
    p.add_argument("--config", type=pathlib.Path, default=pathlib.Path("soc-probe.cfg"))
    a = p.parse_args()
    ipaddress.IPv4Address(a.guest_address)
    with socket.socket() as refused, socket.socket() as echo:
        # Keep the first port reserved, but deliberately not listening.
        refused.bind((a.bind, 0))
        echo.bind((a.bind, 0))
        echo.listen(8)
        a.config.write_text(
            f"{a.guest_address} {refused.getsockname()[1]} {echo.getsockname()[1]}\n",
            encoding="ascii",
        )
        print(f"Copy {a.config} to the guest SD root. Keep this server running.", flush=True)
        print("Ctrl+C stops the probe.", flush=True)
        try:
            while True:
                peer, _ = echo.accept()
                with peer:
                    peer.settimeout(5)
                    try:
                        data = peer.recv(1)
                        if data:
                            peer.sendall(data)
                            print("Echo successful", flush=True)
                    except OSError as exc:
                        print(f"Peer I/O failed: {exc}", flush=True)
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
