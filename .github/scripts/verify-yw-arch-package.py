#!/usr/bin/env python3
"""Validate the exact Arch package preserved by the release build."""
import hashlib
import pathlib
import re
import sys

def verify(directory, tag, sha):
    if not re.fullmatch(r"yw-v[0-9]+\.[0-9]+\.[0-9]+", tag) or not re.fullmatch(r"[a-f0-9]{40}", sha):
        raise ValueError("Invalid release provenance")
    name = f"azahar-yw-git-{tag[4:]}.r0.g{sha[:12]}-1-x86_64.pkg.tar.zst"
    expected = {name, "RELEASE_TAG", "SOURCE_SHA", "SHA256SUMS.txt"}
    if {p.name for p in directory.iterdir()} != expected:
        raise ValueError("Missing or unexpected Arch artifact files")
    for filename in expected:
        p = directory / filename
        if not p.is_file() or p.is_symlink() or p.stat().st_size == 0:
            raise ValueError(f"Invalid artifact file: {filename}")
    if (directory / "RELEASE_TAG").read_text().strip() != tag or (directory / "SOURCE_SHA").read_text().strip() != sha:
        raise ValueError("Arch artifact provenance mismatch")
    with (directory / name).open("rb") as f:
        digest = hashlib.file_digest(f, "sha256").hexdigest()
    if (directory / "SHA256SUMS.txt").read_text().strip() != f"{digest}  {name}":
        raise ValueError("Arch package checksum mismatch")
    print(f"Verified {name}: {digest}")

if __name__ == "__main__":
    verify(pathlib.Path(sys.argv[1]), sys.argv[2], sys.argv[3])
