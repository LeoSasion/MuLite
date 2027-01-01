#!/usr/bin/env python3
"""Linux, 400 actors on the real pose worker team. CSV timings exclude pacing."""
import argparse
import filecmp
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

from check_pose import PLAYER, UNITS, build, models, restore


def build_wasm(tree, output, units):
    src = tree.resolve() / "client/src"
    subprocess.run([os.environ.get("EMXX", "em++"), "-std=c++17", "-O2", "-UNDEBUG",
                    "-msimd128", "-msse2", "-pthread", "-fno-strict-aliasing",
                    "-ffp-contract=off", "-sPTHREAD_POOL_SIZE=3", "-sNODERAWFS=1",
                    "-sENVIRONMENT=node", "-sINITIAL_MEMORY=268435456",
                    "-sSTACK_SIZE=2097152", "-sEXIT_RUNTIME=1", "-I", src,
                    Path(__file__).resolve().with_name("pose_batch.cpp"),
                    *(src/name for name in units), "-o", output], check=True)


def profile(assets, before, after, pairs, interval):
    print("pair,live,reference_first,reference_cpu_us,candidate_cpu_us")
    for pair in range(pairs):
        order = (before, after) if pair % 2 == 0 else (after, before)
        samples = {}
        for binary in order:
            output = subprocess.check_output(
                [binary, "0", "1", PLAYER, str(pair)], cwd=assets, text=True)
            samples[binary] = dict(line.split(",") for line in output.splitlines())
            time.sleep(interval / 1000)
        for live, value in samples[before].items():
            print(pair, live, int(order[0] == before), value, samples[after][live],
                  sep=",", flush=True)


def run(args, work):
    assets = (args.game/"client/bin/Client").resolve()
    models(assets)
    baseline = restore(args.game, work, args.release)
    original, current = work/"original", work/"current"
    guards = Path(__file__).resolve().with_name("pose_batch_guards.cpp")
    units = tuple(guards if name == "game/entity/ObjectPose.cpp" else name for name in UNITS)
    for tree, binary in ((baseline, original), (args.game, current)):
        if args.wasm:
            js = binary.with_suffix(".js")
            build_wasm(tree, js, units)
            command = [os.environ.get("NODE", "node"), js]
        else:
            build(tree, binary, args.sanitize, source="pose_batch.cpp", units=units)
            command = [binary]
        command.extend(["0", str(args.hz), PLAYER])
        if binary == current:
            command.append("--check-wrap")
        with binary.with_suffix(".bin").open("wb") as trace:
            subprocess.run(command, cwd=assets, stdout=trace, check=True)
    a, b = original.with_suffix(".bin"), current.with_suffix(".bin")
    if a.stat().st_size != 49_766_400 or not filecmp.cmp(a, b, shallow=False):
        raise SystemExit("Mismatch in 400-actor worker batch")
    print(f"Matched {a.stat().st_size} bytes across 32 batches of 400 actors", file=sys.stderr)
    if args.prepare_pairs:
        profile(assets, original, current, args.prepare_pairs, args.interval_ms)
    if args.seconds:
        subprocess.run([current, str(args.seconds), str(args.hz), PLAYER], cwd=assets, check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, help="prepared candidate Mu-Linux tree")
    parser.add_argument("--release", type=Path, help="c3f370e release/ directory for shallow clones")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--wasm", action="store_true", help="check wasm32 SIMD with three workers under Node")
    mode.add_argument("--sanitize", action="store_true", help="check both batch traces with ASan and UBSan")
    mode.add_argument("--prepare-pairs", default=0, type=int,
                      help="alternate process CPU measurements for 17, 18, 100 and 400 actors")
    parser.add_argument("--interval-ms", type=int, default=1000, help="pause between timed processes")
    mode.add_argument("--seconds", default=0, type=int, help="optional paced soak after the trace comparison")
    parser.add_argument("--hz", default=10, type=int, help="pose batches per second, default 10")
    args = parser.parse_args()
    if not 0 <= args.seconds <= 7200 or not 1 <= args.hz <= 60:
        parser.error("Expected 0–7200 seconds and 1–60 Hz")
    if not 0 <= args.prepare_pairs <= 1000 or not 0 <= args.interval_ms <= 60000:
        parser.error("Expected 0–1000 preparation pairs and 0–60000 ms intervals")
    with tempfile.TemporaryDirectory() as work:
        run(args, Path(work).resolve())
