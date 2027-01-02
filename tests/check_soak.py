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
        defines = ["-DSOAK_REVISIT"] if args.revisit else []
        if args.revisit_gap_ms is not None:
            defines.append(f"-DSOAK_REVISIT_GAP_MS={args.revisit_gap_ms}")
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O3", "-DNDEBUG", *defines,
                        "-I", args.game.resolve()/"client/src", ROOT/"tests/runtime_soak.cpp",
                        "before.cpp", "after.cpp", "-o", "soak"], cwd=work, check=True)
        if args.revisit:
            subprocess.run(["./soak", *map(str, args.revisit)], cwd=work, check=True)
            return
        flags = ["fast"] if args.fast else []
        if args.profile_cpu:
            flags.append("cpu")
        if args.timeline:
            flags.extend(["timeline", args.timeline.resolve()])
        if args.resources:
            flags.append("resources")
        subprocess.run(["./soak", str(args.seconds), *flags], cwd=work, check=True)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("game", type=Path, help="prepared candidate tree")
    ap.add_argument("--seconds", type=int, help="simulated seconds, default 60")
    ap.add_argument("--fast", action="store_true", help="replay without real-time pacing")
    ap.add_argument("--profile-cpu", action="store_true", help="append process CPU and slow tick diagnostics")
    ap.add_argument("--timeline", type=Path, metavar="CSV",
                    help="also record each tick's CPU and wall time in a new CSV, enabling --profile-cpu")
    ap.add_argument("--resources", action="store_true",
                    help="append start delay, page faults and context switches to a paced --timeline")
    ap.add_argument("--revisit", nargs="+", metavar="TICK", type=int,
                    help="replay selected 1-based worst_wall_tick values with per-phase CPU clocks and 8 retries")
    ap.add_argument("--revisit-gap-ms", type=int,
                    help="sleep after untimed steps leading to --revisit targets (default 40 ms)")
    ap.add_argument("--reference", type=Path, help="c3f370e path.patch for shallow clones")
    args = ap.parse_args()
    if args.resources and (not args.timeline or args.fast):
        ap.error("--resources requires --timeline and real-time pacing")
    if args.revisit_gap_ms is not None and (not args.revisit or args.revisit_gap_ms <= 0):
        ap.error("--revisit-gap-ms requires --revisit and a positive delay")
    if args.revisit:
        if args.profile_cpu or args.timeline or args.fast or args.seconds is not None:
            ap.error("--revisit uses its own clocks and pacing")
        if min(args.revisit) < 1 or max(args.revisit) > 86400*25 or args.revisit != sorted(set(args.revisit)):
            ap.error("use strictly increasing 1-based ticks within 24 simulated hours")
    if args.seconds is None:
        args.seconds = 60
    if args.timeline:
        if args.timeline.exists():
            ap.error("--timeline needs a new output file")
        args.profile_cpu = True
    if not 1 <= args.seconds <= 86400:
        ap.error("seconds must be in [1, 86400]")
    run(args)
