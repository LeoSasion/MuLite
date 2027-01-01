#!/usr/bin/env python3
"""Linux 25 Hz synthetic replay with per-minute CSV output on stdout."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

from check_pathfinding import DIGEST, ORIGINAL, PATCH, ROOT, extract


def run(args):
    original = (args.reference.read_bytes() if args.reference else
                subprocess.check_output(["git", "show", ORIGINAL + ":" + PATCH], cwd=ROOT))
    if hashlib.sha256(original).hexdigest() != DIGEST:
        raise ValueError("Expected original c3f370e path.patch")
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        extract(original, work/"before.cpp", True)
        extract((ROOT/PATCH).read_bytes(), work/"after.cpp", False)
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O3", "-DNDEBUG",
                        "-I", args.game.resolve()/"client/src", ROOT/"tests/runtime_soak.cpp",
                        "before.cpp", "after.cpp", "-o", "soak"], cwd=work, check=True)
        flags = ["fast"] if args.fast else []
        if args.profile_cpu:
            flags.append("cpu")
        subprocess.run(["./soak", str(args.seconds), *flags], cwd=work, check=True)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("game", type=Path, help="prepared candidate tree")
    ap.add_argument("--seconds", type=int, default=60, help="simulated seconds, default 60")
    ap.add_argument("--fast", action="store_true", help="replay without real-time pacing")
    ap.add_argument("--profile-cpu", action="store_true", help="append process CPU and slow tick diagnostics")
    ap.add_argument("--reference", type=Path, help="c3f370e path.patch for shallow clones")
    args = ap.parse_args()
    if not 1 <= args.seconds <= 86400:
        ap.error("seconds must be in [1, 86400]")
    run(args)
