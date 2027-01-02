#!/usr/bin/env python3
"""Linux 25 Hz synthetic replay with per-minute CSV output on stdout."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile
import time

from check_pathfinding import DIGEST, ORIGINAL, PATCH, ROOT, extract


def targets(source, follow, deadline=None):
    """Yield (tick, measure). Advance at window boundaries even in quiet windows."""
    expected = 0
    line = ""
    if deadline is None:
        deadline = time.monotonic() + 150
    while not follow or expected <= follow:
        line += source.readline()
        if not line.endswith("\n"):
            if not follow:
                if line or expected <= 1:
                    raise ValueError("incomplete or empty runtime timeline")
                return
            if time.monotonic() >= deadline:
                raise TimeoutError(f"no complete row for tick {expected}")
            time.sleep(1)
            continue
        if expected == 0:
            if line.rstrip().split(",")[:3] != ["tick", "wall_us", "cpu_us"]:
                raise ValueError("expected a runtime timeline")
            expected = 1
            line = ""
            deadline = time.monotonic() + 150
            continue
        tick, wall, cpu = map(int, line.split(",")[:3])
        if tick != expected or tick > 86400*25 or min(wall, cpu) < 0:
            raise ValueError(f"invalid runtime timeline at tick {expected}")
        slow = max(wall, cpu) > 50000
        if slow or tick % 1500 == 0 or tick == follow:
            yield tick, int(slow)
        expected += 1
        line = ""
        deadline = time.monotonic() + 150


def replay_timeline(args, work):
    # A follower can finish compiling before its producer. Include file
    # creation and a partially published header in the header timeout.
    deadline = time.monotonic() + 150
    while True:
        try:
            timeline = args.revisit_timeline.open()
            break
        except FileNotFoundError:
            if not args.follow_ticks or time.monotonic() >= deadline:
                raise
            time.sleep(1)
    with timeline as source:
        with subprocess.Popen(["./soak", "--stream"], cwd=work, stdin=subprocess.PIPE, text=True) as proc:
            for tick, measure in targets(source, args.follow_ticks, deadline):
                print(tick, measure, file=proc.stdin, flush=True)
    if proc.returncode:
        raise subprocess.CalledProcessError(proc.returncode, proc.args)


def run(args):
    original = (args.reference.read_bytes() if args.reference else
                subprocess.check_output(["git", "show", ORIGINAL + ":" + PATCH], cwd=ROOT))
    if hashlib.sha256(original).hexdigest() != DIGEST:
        raise ValueError("Expected original c3f370e path.patch")
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        extract(original, work/"before.cpp", True)
        extract((ROOT/PATCH).read_bytes(), work/"after.cpp", False)
        defines = ["-DSOAK_REVISIT"] if args.revisit or args.revisit_timeline else []
        if args.phases:
            defines.append("-DSOAK_PHASES")
        if args.revisit_gap_ms is not None:
            defines.append(f"-DSOAK_REVISIT_GAP_MS={args.revisit_gap_ms}")
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O3", "-DNDEBUG", *defines,
                        "-I", args.game.resolve()/"client/src", ROOT/"tests/runtime_soak.cpp",
                        "before.cpp", "after.cpp", "-o", "soak"], cwd=work, check=True)
        if args.revisit_timeline:
            replay_timeline(args, work)
            return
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
    ap.add_argument("--phases", action="store_true",
                    help="include per-tick CPU clocks for both paths, packets and cape in --resources")
    ap.add_argument("--revisit", nargs="+", metavar="TICK", type=int,
                    help="replay selected 1-based worst_wall_tick values with per-phase CPU clocks and 8 retries")
    ap.add_argument("--revisit-timeline", type=Path, metavar="CSV",
                    help="replay all ticks above 50 ms wall or CPU in an existing timeline")
    ap.add_argument("--follow-ticks", type=int, metavar="COUNT",
                    help="follow the timeline until COUNT ticks (150 s without a row stops the reader)")
    ap.add_argument("--revisit-gap-ms", type=int,
                    help="sleep after untimed steps leading to --revisit targets (default 40 ms)")
    ap.add_argument("--reference", type=Path, help="c3f370e path.patch for shallow clones")
    args = ap.parse_args()
    if args.phases and not args.resources:
        ap.error("--phases requires --resources")
    if args.resources and (not args.timeline or args.fast):
        ap.error("--resources requires --timeline and real-time pacing")
    if args.follow_ticks is not None and (not args.revisit_timeline or not 1 <= args.follow_ticks <= 86400*25):
        ap.error("--follow-ticks needs --revisit-timeline and 1..2160000 ticks")
    if args.revisit_timeline and args.revisit:
        ap.error("choose --revisit or --revisit-timeline")
    replay = args.revisit or args.revisit_timeline
    if args.revisit_gap_ms is not None and (not replay or args.revisit_gap_ms <= 0):
        ap.error("--revisit-gap-ms requires --revisit and a positive delay")
    if replay:
        if args.profile_cpu or args.timeline or args.fast or args.seconds is not None:
            ap.error("--revisit uses its own clocks and pacing")
    if args.revisit:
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
