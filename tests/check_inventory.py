#!/usr/bin/env python3
"""Replay F3:10 through PacketInbox and the release inventory implementation."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PATCHES = ROOT / "release/patches/client"


def inventory_source():
    name = "client/src/game/item/Item_Inventory.cpp"
    data = (PATCHES / "game/item.patch").read_bytes()
    block = data.split(f"diff --git a/{name} b/{name}\n".encode())[1].split(b"diff --git ")[0]
    expected = block.splitlines()[0].split(b"..")[1].split()[0]
    source = b"".join(line[1:] for line in block.splitlines(keepends=True)[5:]
                      if line[:1] in (b" ", b"+"))
    if subprocess.check_output(["git", "hash-object", "--stdin"], input=source).strip() != expected:
        raise ValueError("expected a complete Item_Inventory.cpp hunk")
    return b"".join(line for line in source.splitlines(keepends=True) if not line.startswith(b"#include"))


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        subprocess.run(["git", "init", "-q"], cwd=work, check=True)
        subprocess.run(["git", "apply", "--include=client/src/net/PacketInbox.h",
                        PATCHES / "net.patch"], cwd=work, check=True)
        (work / "inventory.inc").write_bytes(inventory_source())
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O2", "-Wall", "-Wextra",
                        "-I.", "-Iclient/src", ROOT / "tests/inventory.cpp", "-o", "check"],
                       cwd=work, check=True)
        subprocess.run(["./check"], cwd=work, check=True)
