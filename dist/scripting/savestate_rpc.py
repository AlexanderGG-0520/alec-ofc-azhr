#!/usr/bin/env python3
"""Request a local Azahar savestate operation (acceptance, not completion)."""
import argparse
import secrets
import socket
import struct

HEADER = struct.Struct("<IIII")
ARGS = struct.Struct("<II")
VERSION = 1
PORT = 45987


def request_state(load: bool, slot: int, timeout: float = 20.0) -> bool:
    if not 0 <= slot <= 10:
        raise ValueError("slot must be between 0 and 10")
    request_id = secrets.randbits(32)
    kind = 10 if load else 9
    payload = ARGS.pack(slot, 0)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as client:
        client.settimeout(timeout)
        client.connect(("127.0.0.1", PORT))
        client.send(HEADER.pack(VERSION, request_id, kind, len(payload)) + payload)
        # Do not retry: a lost reply does not imply that the operation was rejected.
        reply = client.recv(1024)
    if len(reply) != HEADER.size + 4:
        return False
    version, reply_id, reply_kind, size = HEADER.unpack_from(reply)
    return (version == VERSION and reply_id == request_id and reply_kind == kind
            and size == 4 and struct.unpack_from("<I", reply, HEADER.size)[0] == 1)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("operation", choices=("save", "load"))
    parser.add_argument("slot", type=int, choices=range(11))
    args = parser.parse_args()
    try:
        accepted = request_state(args.operation == "load", args.slot)
    except OSError as error:
        print(f"No confirmed reply: {error}. Do not automatically retry.")
        return 1
    print("Request accepted; check emulator for completion." if accepted else "Request rejected.")
    return 0 if accepted else 1


if __name__ == "__main__":
    raise SystemExit(main())
