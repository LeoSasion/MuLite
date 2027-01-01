#!/usr/bin/env python3
"""Check route prefixes and blocked retries on the installed Lost Tower floor."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

from check_pathfinding import DIGEST, ORIGINAL, PATCH, ROOT, extract, unit


def run(args, work):
    baseline = (args.reference.read_bytes() if args.reference else
                subprocess.check_output(["git", "show", ORIGINAL + ":" + PATCH], cwd=ROOT))
    if hashlib.sha256(baseline).hexdigest() != DIGEST:
        raise ValueError("Expected original V8.9.0 path.patch")
    extract(baseline, work/"before.cpp", True)
    game = args.game.resolve()
    src = game/"client/src"
    route = "client/src/game/path/PathFinder.cpp"
    if unit((ROOT/PATCH).read_bytes(), route) != (game/route).read_bytes():
        raise ValueError("PathFinder.cpp differs from the installed release patch")
    flags = [os.environ.get("CXX", "c++"), "-std=c++17", "-O2", "-ffunction-sections",
             "-fdata-sections", "-I", src]
    if args.sanitize:
        flags += ["-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-fno-sanitize-recover=all"]
    objects = []
    for source in (work/"before.cpp", game/route, src/"game/terrain/Terrain.cpp",
                   src/"game/math/Geometry.cpp", src/"game/math/Math_3D.cpp"):
        obj = work/(source.stem + ".o")
        subprocess.run([*flags, "-DNDEBUG", "-c", source, "-o", obj], check=True)
        objects.append(obj)
    subprocess.run([*flags, "-Wl,--gc-sections", ROOT/"tests/respawn_paths.cpp", *objects,
                    "-o", work/"paths"], check=True)
    floor = game/"client/bin/Client/Content/map/04-LostTower/terrain/Floor1.mlt"
    subprocess.run([work/"paths", floor, str(args.cycles)], check=True)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("game", type=Path)
    ap.add_argument("--reference", type=Path, help="V8.9.0 path.patch for shallow clones")
    ap.add_argument("--cycles", type=int, default=1024, help="five route queries per cycle and seed")
    ap.add_argument("--sanitize", action="store_true")
    args = ap.parse_args()
    if not 1 <= args.cycles <= (2**31-1)//40:
        ap.error("invalid cycle count")
    with tempfile.TemporaryDirectory() as temp:
        run(args, Path(temp).resolve())
