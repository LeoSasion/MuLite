#!/usr/bin/env python3
"""Exercise real render-state capture, restoration and particle slot reuse."""
import argparse
import os
from pathlib import Path
import statistics
import subprocess
import tempfile
import time

HERE = Path(__file__).resolve().parent
UNITS = [
    "game/frame/RenderDerivedState.cpp", "game/frame/RenderFxSnapshots.cpp",
    "game/frame/RenderSnapshots.cpp", "render/effects/Particle_Spawn.cpp",
    "render/ResourceTables.cpp", "globals.cpp",
]


def command(binary):
    if binary.suffix == ".js":
        # Compile Wasm before counting steps. No browser, renderer or GPU.
        return [os.environ.get("NODE", "node"), "--no-liftoff", "--no-wasm-lazy-compilation",
                "--single-threaded", binary]
    return [binary]


def build(tree, output, sanitize, burst, soak=False, profile=None):
    src = tree.resolve() / "client/src"
    flags = (["-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"]
             if sanitize else ["-O3"])
    units = list(UNITS)
    if profile is not None:
        flags.append(f"-DMU_CAPTURE_PROFILE={int(profile == 'on')}")
        units.append("render/RenderProfile.cpp")
    if soak:
        flags += ["-DMU_DERIVED_SOAK"]
    compiler = os.environ.get("CXX", "c++")
    if output.suffix == ".js":
        compiler = os.environ.get("EMXX", "em++")
        flags += ["-ffp-contract=off", "-msimd128", "-msse2", "-UNDEBUG", "-DMU_NODE_CLOCK",
                  "-sENVIRONMENT=node", "-sINITIAL_MEMORY=268435456", "-sSTACK_SIZE=2097152",
                  "-sEXIT_RUNTIME=1"]
    elif burst or soak:
        flags += ["-ffp-contract=off", "-no-pie"]
    subprocess.run([compiler, "-std=c++17", *flags,
                    "-fno-strict-aliasing", "-ffunction-sections", "-fdata-sections",
                    "-Wl,--gc-sections", "-I", src, HERE / "derived_state.cpp",
                    *(src / name for name in units), "-o", output], check=True)
    subprocess.run(command(output), check=True, stdout=subprocess.DEVNULL if burst or soak else None)


def sample_bursts(before, current, pairs, interval, mode):
    """Rotate all six orders. Run the reference twice to expose timing noise."""
    if mode == "mix":
        print("seed,build,profile,live,round,capture_ns,work_ns,restore_ns")
    elif mode == "order":
        print("seed,build,live,order,round,capture_ns,forget_ns,restore_ns")
    else:
        print("seed,build,live,burst,reused,round,capture_ns,spawn_ns,probe_ns,restore_ns")
    programs = {"before": before, "current": current, "control": before}
    labels = ["control", "current", "before"]
    first = True
    for seed in range(1751, 1751 + pairs):
        start = seed % 3
        order = labels[start:] + labels[:start]
        for name in (order[::-1] if seed % 2 else order):
            if not first:
                time.sleep(interval / 1000)
            first = False
            rows = subprocess.check_output([*command(programs[name]), mode, str(seed)], text=True).splitlines()
            if len(rows) != (14*6 if mode == "mix" else 3*6*4):
                raise RuntimeError(f"Incomplete burst sample for {name}, seed {seed}")
            for row in rows:
                print(seed, name, row, sep=",")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, help="prepared game tree")
    parser.add_argument("--before", type=Path, help="optional earlier prepared game tree")
    parser.add_argument("--sanitize", action="store_true")
    parser.add_argument("--profile", choices=("on", "off"),
                        help="native paired replay with real profiling scopes and a counting timer")
    parser.add_argument("--node", action="store_true",
                        help="run correctness or paired process CPU samples in Node with Emscripten SIMD")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--bench", action="store_true", help="report median CPU us for capture, spawn and restore")
    mode.add_argument("--burst-pairs", type=int, default=0,
                      help="paired CPU samples of fresh and reused slots, with a self-control")
    mode.add_argument("--order-pairs", type=int, default=0,
                      help="64 direct retirements in forward, reverse, shuffled and repeated order")
    mode.add_argument("--mix-pairs", type=int, default=0,
                      help="compare capture and restore for 14 mixed FX and actor loads")
    mode.add_argument("--soak", type=int, default=0, metavar="STEPS",
                      help="Linux paced replay with FX history, slot reuse, scene reloads and RSS")
    parser.add_argument("--interval-ms", type=int, default=1000,
                        help="pause between burst processes or between soak steps")
    args = parser.parse_args()
    pairs = args.burst_pairs or args.order_pairs or args.mix_pairs
    if pairs < 0 or args.soak < 0 or args.interval_ms < 0:
        parser.error("sample count and interval must be nonnegative")
    if args.soak and (args.before or args.soak > 2147483646 or args.interval_ms > 2147483647):
        parser.error("use one tree per replay and signed 32-bit step/interval values")
    if args.profile and (args.soak or args.node or args.bench):
        parser.error("--profile supports native correctness and paired samples only")
    if args.node and (args.soak or args.bench or args.sanitize):
        parser.error("--node supports correctness and paired samples only")
    if pairs and (not args.before or args.sanitize):
        parser.error("paired measurements require --before and an unsanitized build")
    with tempfile.TemporaryDirectory() as temp:
        binaries = []
        for name, tree in [("before", args.before), ("current", args.game)]:
            if tree:
                binary = Path(temp) / (name + ".js" if args.node else name)
                build(tree, binary, args.sanitize, pairs, args.soak, args.profile)
                binaries.append(binary)
        if args.soak:
            subprocess.run([binaries[0], "soak", str(args.soak), str(args.interval_ms)], check=True)
            return
        if pairs:
            mode = "mix" if args.mix_pairs else "order" if args.order_pairs else "burst"
            sample_bursts(*binaries, pairs, args.interval_ms, mode)
        if not args.bench:
            return
        samples = {}
        for i in range(11):
            for binary in (binaries if i % 2 else binaries[::-1]):
                result = subprocess.check_output([binary, "bench"], text=True)
                for row in result.splitlines():
                    key, value = row.split()
                    samples.setdefault(key, {}).setdefault(binary, []).append(float(value))
        print("live_kind_burst", *(binary.name for binary in binaries))
        for key, data in samples.items():
            print(key, *(statistics.median(data[binary]) for binary in binaries))


if __name__ == "__main__":
    main()
