#!/usr/bin/env python3
"""Replay character, equipment and item presentation on the CPU without graphics."""
import argparse
import filecmp
import os
from pathlib import Path
import statistics
import subprocess
import tempfile
import time

from check_render_owners import UNITS
from check_visual_suite import restore

HERE = Path(__file__).resolve().parent


def build(tree, binary, args):
    src = tree.resolve() / "client/src"
    cxx = os.environ.get("CXX", "c++")
    flags = ["-O3"]
    if args.sanitize:
        flags = ["-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"]
    if args.soak:
        flags.append("-DACTOR_SOAK")
    if args.wasm:
        cxx = os.environ.get("EMXX", "em++")
        flags = ["-O2", "-msimd128", "-msse2", "-sNODERAWFS=1", "-sENVIRONMENT=node",
                 "-sINITIAL_MEMORY=268435456", "-sSTACK_SIZE=2097152", "-sEXIT_RUNTIME=1"]
    subprocess.run([cxx, "-std=c++17", *flags, "-UNDEBUG", "-ffp-contract=off",
                    "-fno-strict-aliasing", "-ffunction-sections", "-fdata-sections",
                    "-I", src, HERE/"actor_interpolation.cpp", *(src/unit for unit in UNITS),
                    "-Wl,--gc-sections", "-o", binary], check=True)
    command = ["node", binary] if args.wasm else [binary]
    trace = binary.with_suffix(".bin")
    with trace.open("wb") as target:
        subprocess.run(command, stdout=target, check=True)
    return trace


def bench(before, after, pairs, interval_ms):
    samples = {before: {}, after: {}}
    for seed in range(pairs):
        for binary in ((before, after) if seed % 2 else (after, before)):
            rows = subprocess.check_output([binary, str(seed)], text=True).splitlines()
            assert sorted(row.split(",")[0] for row in rows) == list("012345")
            for row in rows:
                scene, capture, draw = row.split(",")
                for key, value in [("capture", capture), ("apply", draw)]:
                    samples[binary].setdefault((scene, key), []).append(float(value))
            time.sleep(interval_ms/1000)
    print("actors parts items phase   median_before_us median_after_us paired_change wins")
    for i, profile in enumerate(("0 0 0", "1 0 0", "1 5 1", "17 8 24", "100 11 100", "400 11 1000")):
        for phase in ("capture", "apply"):
            x, y = [samples[b][str(i), phase] for b in (before, after)]
            ratios = [b/a-1 for a, b in zip(x, y) if a]
            change = f"{statistics.median(ratios):+.2%}" if ratios else "n/a"
            wins = sum(b < a for a, b in zip(x, y))
            print(f"{profile:18} {phase:7} {statistics.median(x):11.3f} {statistics.median(y):14.3f}"
                  f" {change:>14} {wins}/{pairs}")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("game", type=Path, help="prepared candidate tree")
    ref = ap.add_mutually_exclusive_group()
    ref.add_argument("--before", type=Path, help="earlier prepared tree")
    ref.add_argument("--release", type=Path, help="original release directory for shallow clones")
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument("--pairs", type=int, default=0, help="paired native process CPU timings")
    mode.add_argument("--sanitize", action="store_true")
    mode.add_argument("--wasm", action="store_true", help="compare wasm32 SIMD in Node")
    mode.add_argument("--soak", type=int, default=0, help="paced Linux candidate replay steps after comparison")
    ap.add_argument("--samples", type=Path, help="new CSV path for --soak")
    ap.add_argument("--interval-ms", type=int, default=500, help="pause between timed processes or checked steps")
    args = ap.parse_args()
    if not 0 <= args.pairs <= 10000 or args.interval_ms < 0:
        ap.error("expected 0..10000 pairs and nonnegative pacing")
    if bool(args.samples) != bool(args.soak) or not 0 <= args.soak <= 1000000:
        ap.error("use --soak 1..1000000 with --samples")
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp).resolve()
        baseline = args.before or restore(args.game, work, args.release)
        ext = ".js" if args.wasm else ""
        before, after = work/("reference"+ext), work/("candidate"+ext)
        expected = build(baseline, before, args)
        actual = build(args.game, after, args)
        if not expected.stat().st_size or not filecmp.cmp(expected, actual, shallow=False):
            raise SystemExit("Different character, equipment or item trace")
        print(f"PASS {expected.stat().st_size} matched trace bytes")
        if args.soak:
            with args.samples.open("x") as output:
                subprocess.run([after, str(args.soak), str(args.interval_ms)], stdout=output, check=True)
        if args.pairs:
            bench(before, after, args.pairs, args.interval_ms)


if __name__ == "__main__":
    main()
