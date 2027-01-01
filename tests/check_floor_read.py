#!/usr/bin/env python3
"""Check file and memory MLT1 readers against the pinned V8.9.0 reader."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

from check_terrain_light import DIGEST, ORIGINAL, PATCH, ROOT


def run(args, work):
    ref = (args.reference.read_bytes() if args.reference else
           subprocess.check_output(["git", "show", ORIGINAL + ":" + PATCH], cwd=ROOT))
    if hashlib.sha256(ref).hexdigest() != DIGEST:
        raise ValueError("Expected c3f370e terrain.patch")
    header = Path("client/src/game/terrain/TowerFloor.h")
    subprocess.run(["git", "init", "-q"], cwd=work, check=True)

    def extract(patch, *names):
        options = ["--include=" + header.with_stem(name).as_posix() for name in names]
        subprocess.run(["git", "apply", *options, "-"], cwd=work, input=patch, check=True)

    extract(ref, "TowerFloor")
    (work/header).rename(work/"before.h")
    extract((ROOT/PATCH).read_bytes(), "TowerFloor", "LiteMaps", "Tower")
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O3", "-I.", "-Iclient/src",
                    ROOT/"tests/floor_read.cpp", "-o", "read"], cwd=work, check=True)
    subprocess.run(["./read", str(args.floor.resolve()) if args.floor else "-", str(args.pairs)],
                   cwd=work, check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--reference", type=Path, help="V8.9.0 terrain.patch for shallow clones")
    parser.add_argument("--floor", type=Path, help="also use the installed Floor1.mlt")
    parser.add_argument("--pairs", type=int, default=0, help="optional paired CPU trials")
    options = parser.parse_args()
    if options.pairs < 0:
        parser.error("pairs must be nonnegative")
    with tempfile.TemporaryDirectory() as directory:
        run(options, Path(directory))
