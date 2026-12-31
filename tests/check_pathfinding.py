#!/usr/bin/env python3
"""Compile the shipped A* and its V8.9.0 counterpart without the rest of the client."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PATCH = "release/patches/client/game/path.patch"
ORIGINAL = "c3f370e2f381541606556aee2f9527eb73bbdb82"
DIGEST = "29e6b0062ed40afeabfff9612890614811d0b0b5f852d45a575a99107df6e12f"


def extract(patch, dest, reference):
    # The consolidated diff contains the entire translation unit in one hunk.
    # Reject partial reconstructions before narrowing to the route functions.
    path = "client/src/game/path/PathFinder.cpp"
    block = patch.split(f"diff --git a/{path} b/{path}\n".encode())[1].split(b"diff --git ")[0]
    expected = block.splitlines()[0].split(b"..")[1].split()[0]
    data = b"".join(line[1:] for line in block.splitlines(keepends=True)[5:] if line[:1] in (b" ", b"+"))
    if subprocess.check_output(["git", "hash-object", "--stdin"], input=data).strip() != expected:
        raise ValueError("PathFinder.cpp must be a complete hunk")
    start = data.index(b"static int PF_AStar(")
    end = data.index(b"\n}", data.index(b"unsigned int __cdecl Path_FindRoute(")) + 2
    code = data[start:end]
    if reference:
        code = code.replace(b"Path_FindRoute(", b"BeforeRoute(")
    dest.write_bytes(b'#include "game/terrain/TowerGrid.h"\n#include <cstring>\n#define __cdecl\n' + code + b"\n")


def run(work, original, bench):
    if hashlib.sha256(original).hexdigest() != DIGEST:
        raise ValueError("expected original c3f370e path.patch")
    subprocess.run(["git", "init", "-q"], cwd=work, check=True)
    terrain = ROOT / "release/patches/client/game/terrain.patch"
    includes = ["--include=client/src/game/terrain/" + h + ".h" for h in ("TowerGrid", "LiteMaps", "Tower")]
    subprocess.run(["git", "apply", *includes, terrain], cwd=work, check=True)
    extract(original, work / "baseline.cpp", True)
    extract((ROOT / PATCH).read_bytes(), work / "current.cpp", False)
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O3", "-DNDEBUG", "-DCOMPARE_ROUTES",
                    "-Iclient/src", "baseline.cpp", "current.cpp", ROOT / "tests/pathfinding.cpp",
                    "-o", "routes"], cwd=work, check=True)
    subprocess.run(["./routes"] + (["--bench"] if bench else []), cwd=work, check=True)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--reference", type=Path, help="original path.patch for shallow clones")
    ap.add_argument("--bench", action="store_true")
    args = ap.parse_args()
    original = (args.reference.read_bytes() if args.reference else
                subprocess.check_output(["git", "show", ORIGINAL + ":" + PATCH], cwd=ROOT))
    with tempfile.TemporaryDirectory() as temp:
        run(Path(temp), original, args.bench)
