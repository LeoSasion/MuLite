#!/usr/bin/env python3
"""Linux, 400 actors on the real pose worker team. CSV timings exclude pacing."""
import argparse
import filecmp
import os
from pathlib import Path
import subprocess
import sys
import tempfile

from check_pose import PLAYER, UNITS, build, models, restore


def run(args, work):
    assets = (args.game/"client/bin/Client").resolve()
    models(assets)
    baseline = restore(args.game, work, args.release)
    original, current = work/"original", work/"current"
    guards = Path(__file__).resolve().with_name("pose_batch_guards.cpp")
    units = tuple(guards if name == "game/entity/ObjectPose.cpp" else name for name in UNITS)
    for tree, binary in ((baseline, original), (args.game, current)):
        build(tree, binary, False, source="pose_batch.cpp", units=units)
        with binary.with_suffix(".bin").open("wb") as trace:
            env = os.environ.copy()
            env.pop("MULITE_TEST_EPOCH_WRAP", None)
            if binary == current:
                env["MULITE_TEST_EPOCH_WRAP"] = "1"
            subprocess.run([binary, "0", str(args.hz), PLAYER], cwd=assets, stdout=trace,
                           env=env, check=True)
    a, b = original.with_suffix(".bin"), current.with_suffix(".bin")
    if not a.stat().st_size or not filecmp.cmp(a, b, shallow=False):
        raise SystemExit("Mismatch in 400-actor worker batch")
    print(f"Matched {a.stat().st_size} bytes across 32 batches of 400 actors", file=sys.stderr)
    if args.seconds:
        subprocess.run([current, str(args.seconds), str(args.hz), PLAYER], cwd=assets, check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, help="prepared candidate Mu-Linux tree")
    parser.add_argument("--release", type=Path, help="c3f370e release/ directory for shallow clones")
    parser.add_argument("--seconds", default=0, type=int, help="optional paced soak after the trace comparison")
    parser.add_argument("--hz", default=10, type=int, help="pose batches per second, default 10")
    args = parser.parse_args()
    if not 0 <= args.seconds <= 7200 or not 1 <= args.hz <= 60:
        parser.error("Expected 0–7200 seconds and 1–60 Hz")
    with tempfile.TemporaryDirectory() as work:
        run(args, Path(work).resolve())
