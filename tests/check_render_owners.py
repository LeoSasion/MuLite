#!/usr/bin/env python3
"""Replay actual owner offsets and sprite positions against pinned V8.9.0."""
import argparse
import os
from pathlib import Path
import statistics
import subprocess
import tempfile
from check_visual_suite import restore

HERE = Path(__file__).resolve().parent
UNITS = ("game/frame/RenderDerivedState.cpp", "game/frame/RenderFxSnapshots.cpp",
         "game/frame/RenderInterpolation.cpp", "game/frame/RenderInterpolationMath.cpp",
         "game/frame/RenderSnapshots.cpp", "render/ResourceTables.cpp", "globals.cpp")


def build(game, binary, sanitize):
    src = game.resolve() / "client/src"
    flags = ["-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"] if sanitize else ["-O3"]
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", *flags, "-ffp-contract=off",
                    "-fno-strict-aliasing", "-ffunction-sections", "-fdata-sections",
                    "-I", src, HERE / "render_owners.cpp", *(src / unit for unit in UNITS),
                    "-Wl,--gc-sections", "-o", binary], check=True)
    return subprocess.check_output([binary])


def bench(before, after):
    samples = {before: {}, after: {}}
    for i in range(11):
        for binary in ((before, after) if i % 2 else (after, before)):
            result = subprocess.check_output([binary, "bench"], text=True)
            for row in result.splitlines():
                key, us = row.split()
                samples[binary].setdefault(key, []).append(float(us))
    for key in samples[before]:
        x, y = samples[before][key], samples[after][key]
        delta = statistics.median((b/a-1)*100 for a, b in zip(x, y))
        wins = sum(b < a for a, b in zip(x, y))
        print(f"{key:12} {statistics.median(x):9.3f} -> {statistics.median(y):9.3f} CPU us "
              f"per full sprite pool, paired {delta:+.2f}% ({wins}/{len(x)})")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("game", type=Path, help="prepared candidate tree")
    ref = ap.add_mutually_exclusive_group()
    ref.add_argument("--before", type=Path, help="earlier prepared tree for incremental comparisons")
    ref.add_argument("--release", type=Path, help="V8.9.0 release/ for shallow clones")
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument("--bench", action="store_true")
    mode.add_argument("--sanitize", action="store_true")
    args = ap.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp).resolve()
        original = args.before or restore(args.game, work, args.release)
        before, after = work / "original", work / "candidate"
        expected = build(original, before, args.sanitize)
        if not expected or build(args.game, after, args.sanitize) != expected:
            raise SystemExit("Owner continuity, position or sprite stream mismatch")
        print(f"PASS 164 replay frames, {len(expected)} matched trace bytes")
        if args.bench:
            bench(before, after)


if __name__ == "__main__":
    main()
