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


def profile(assets, before, after, pairs, interval, consume):
    print("pair,live,reference_first,reference_cpu_us,candidate_cpu_us")
    for pair in range(pairs):
        order = (before, after) if pair % 2 == 0 else (after, before)
        samples = {}
        for binary in order:
            cmd = [binary, "0", "1", PLAYER, str(pair)]
            if consume:
                cmd.append("--consume")
            output = subprocess.check_output(cmd, cwd=assets, text=True)
            samples[binary] = dict(line.split(",") for line in output.splitlines())
            if samples[binary].keys() != {"17", "18", "100", "400"}:
                raise ValueError("Incomplete pose batch profile")
            time.sleep(interval / 1000)
        for live, value in samples[before].items():
            print(pair, live, int(order[0] == before), value, samples[after][live],
                  sep=",", flush=True)


def isolated_pairs(args, work, assets, command, driver, old, current, common):
    for link in ("A", "B"):
        for label, unit in (("before", old), ("current", current)):
            objects = [unit, *common] if link == "A" else [*common, unit]
            subprocess.run([*command, "-Wl,--gc-sections", driver, *objects,
                            "-o", work/f"{label}-{link}"], check=True)
    print("link,seed,position,build,live,tick,prep_ns,read_ns,total_ns")
    labels = ["control", "before", "current"]
    first = True
    for seed in range(args.first_seed, args.first_seed + args.isolated_pairs):
        link = "ABBA"[seed % 4]
        offset = seed % 3
        order = labels[offset:] + labels[:offset]
        for pos, label in enumerate(order[::-1] if seed % 2 else order):
            if not first:
                time.sleep(args.interval_ms / 1000)
            first = False
            name = "before" if label == "control" else label
            rows = subprocess.check_output([work/f"{name}-{link}", "0", "1", PLAYER, str(seed),
                                            "--isolated"], cwd=assets, text=True).splitlines()
            if len(rows) != 32:
                raise ValueError("Incomplete isolated pose batch")
            for row in rows:
                print(link, seed, pos, label, row, sep=",")
            sys.stdout.flush()


def frame_pairs(args, work, assets, baseline):
    # Give the older ObjectPose.cpp distinct symbols. Link the exact same
    # objects in both orders so code layout can be checked separately.
    command = [os.environ.get("CXX", "c++"), "-std=c++17", "-O3", "-ffp-contract=off",
               "-fno-strict-aliasing", "-ffunction-sections", "-fdata-sections", "-pthread"]
    prior = baseline.resolve() / "client/src"
    source = args.game.resolve() / "client/src"
    names = ("PrepareBones", "PrepareBounds", "PrepareSimulation", "BeginBatch",
             "EndBatch", "ReuseBones", "RestoreGeometry")
    old = work / "before.o"
    rename = ["-DBMD_Animation=Before_Animation", *(f"-DObjectPose_{n}=Before_{n}" for n in names)]
    mode = "-DPOSE_BATCH_PAIR"
    if args.isolated_pairs:
        mode, rename = "-DPOSE_BATCH_ISOLATED", []
    subprocess.run([*command, *rename, "-I", prior,
                    "-c", prior/"game/entity/ObjectPose.cpp", "-o", old], check=True)
    # Use standalone shipping translation units on both sides. Including
    # the private guard cases in just one can change compiler inlining.
    files = [Path(__file__).resolve().with_name("pose_batch.cpp"), *(source/name for name in UNITS)]
    objects = [work / f"unit{i}.o" for i in range(len(files))]
    for path, target in zip(files, objects):
        subprocess.run([*command, mode, "-I", source, "-c", path, "-o", target], check=True)
    driver, current, *common = objects
    if args.isolated_pairs:
        return isolated_pairs(args, work, assets, command, driver, old, current, common)
    for link, pair in (("A", (old, current)), ("B", (current, old))):
        subprocess.run([*command, "-Wl,--gc-sections", driver, *pair, *common, "-o", work/link], check=True)
    print("link,seed,live,tick,control,first,before_prep_ns,after_prep_ns,"
          "before_read_ns,after_read_ns,before_total_ns,after_total_ns")
    for seed in range(args.first_seed, args.first_seed + args.frame_pairs):
        if seed != args.first_seed:
            time.sleep(args.interval_ms / 1000)
        link = "ABBA"[seed % 4]
        rows = subprocess.check_output([work/link, "0", "1", PLAYER, str(seed), "--frame-pairs"],
                                       cwd=assets, text=True).splitlines()
        if len(rows) != 128:
            raise ValueError("Incomplete frame pairs")
        for row in rows:
            print(link, row, sep=",")
        sys.stdout.flush()


def run(args, work):
    assets = (args.game/"client/bin/Client").resolve()
    models(assets)
    baseline = args.before or restore(args.game, work, args.release)
    original, current = work/"original", work/"current"
    guards = Path(__file__).resolve().with_name("pose_batch_guards.cpp")
    units = tuple(guards if name == "game/entity/ObjectPose.cpp" else name for name in UNITS)
    if args.frame_pairs or args.isolated_pairs:
        return frame_pairs(args, work, assets, baseline)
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
    if args.prepare_pairs or args.consume_pairs:
        profile(assets, original, current, args.prepare_pairs or args.consume_pairs,
                args.interval_ms, bool(args.consume_pairs))
    if args.seconds:
        command = [current, str(args.seconds), str(args.hz), PLAYER]
        if args.timeline:
            command.extend(["--timeline", args.timeline.absolute()])
        subprocess.run(command, cwd=assets, check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, help="prepared candidate Mu-Linux tree")
    reference = parser.add_mutually_exclusive_group()
    reference.add_argument("--release", type=Path, help="c3f370e release/ directory for shallow clones")
    reference.add_argument("--before", type=Path, help="earlier prepared tree with compatible pose batch API")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--wasm", action="store_true", help="check wasm32 SIMD with three workers under Node")
    mode.add_argument("--sanitize", action="store_true", help="check both batch traces with ASan and UBSan")
    mode.add_argument("--prepare-pairs", default=0, type=int,
                      help="alternate process CPU measurements for 17, 18, 100 and 400 actors")
    mode.add_argument("--consume-pairs", default=0, type=int,
                      help="median main-thread CPU time to consume prepared poses over 13 batches")
    mode.add_argument("--frame-pairs", default=0, type=int,
                      help="compare 16 complete batches per size with a same-process control in each run")
    mode.add_argument("--isolated-pairs", default=0, type=int,
                      help="run 100 and 400 actors in separate old, new and control processes on Linux")
    parser.add_argument("--first-seed", default=0, type=int,
                        help="first input for --frame-pairs or --isolated-pairs, range 0 to 999")
    parser.add_argument("--interval-ms", type=int, default=1000, help="pause between timed processes")
    mode.add_argument("--seconds", default=0, type=int, help="optional paced soak after the trace comparison")
    parser.add_argument("--timeline", type=Path,
                        help="new Linux CSV for each batch's CPU, elapsed time, delay and rusage during --seconds")
    parser.add_argument("--hz", default=10, type=int, help="pose batches per second, default 10")
    args = parser.parse_args()
    if not 0 <= args.seconds <= 7200 or not 1 <= args.hz <= 60:
        parser.error("Expected 0–7200 seconds and 1–60 Hz")
    if args.timeline and (not args.seconds or sys.platform != "linux"):
        parser.error("--timeline requires --seconds on Linux")
    if args.timeline and (args.timeline.exists() or not args.timeline.parent.is_dir()):
        parser.error("--timeline needs a new file in an existing directory")
    count = args.frame_pairs or args.isolated_pairs
    if args.isolated_pairs and sys.platform != "linux":
        parser.error("--isolated-pairs requires Linux")
    if count < 0 or args.first_seed < 0 or args.first_seed + count > 1000 or (args.first_seed and not count):
        parser.error("Expected frame or isolated pair seeds in 0–999")
    if not 0 <= (args.prepare_pairs or args.consume_pairs or args.frame_pairs) <= 1000 or not 0 <= args.interval_ms <= 60000:
        parser.error("Expected 0–1000 pairs and 0–60000 ms intervals")
    with tempfile.TemporaryDirectory() as work:
        run(args, Path(work).resolve())
