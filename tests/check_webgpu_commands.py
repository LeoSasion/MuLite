"""Check WebGPU command order with the Emdawn C headers, no GPU or display."""
import argparse
import hashlib
import os
from pathlib import Path
import statistics
import subprocess
import sys
import tempfile
import time

HERE = Path(__file__).resolve().parent
# Full trace on ee211ef49cdabf63019330f84f31422fce15f092 (native and Wasm).
EXPECTED = "144d36a3a63ccd6f363d0f2defbf8cdf739221aaecb5bd5c1d3e1505cdf29826"

# Mixed casters, clipping and all upload bytes at 5eaac969 on Linux and Node.
PAYLOAD = "ffe17a0b6bf062c63dcc41fa7baba85078b14e240475046b8fdc5974373b4485"


def build(args, game, binary, resets=False):
    compiler = os.environ.get("EMXX", "em++") if args.wasm else os.environ.get("CXX", "c++")
    flags = ["-std=c++17", "-O2", "-ffp-contract=off", "-I", args.include,
             "-I", game.resolve() / "client/src"]
    if args.staging:
        flags += ["-DTEST_STAGING_FAILURES"]
    if resets:
        flags += ["-DSAMPLE_WEBGPU_RESETS"]
    if args.wasm:
        binary = binary.with_suffix(".js")
        flags += ["-sENVIRONMENT=node", "-sWASM_ASYNC_COMPILATION=0", "-sALLOW_MEMORY_GROWTH=1"]
        command = ["node", "--no-liftoff", "--no-wasm-lazy-compilation", binary]
    else:
        flags += ["-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections"]
        command = [binary]
    subprocess.run([compiler, *flags, HERE/"webgpu_commands.cpp", "-o", binary], check=True)
    trace = subprocess.check_output(command)
    digest = hashlib.sha256(trace).hexdigest()
    if digest != EXPECTED:
        raise RuntimeError(f"Unexpected command trace {digest} on {game}")
    print(trace.splitlines()[-1].decode(), f"({len(trace)} bytes, {game})")
    stream = subprocess.check_output([*command, "payload"])
    if hashlib.sha256(stream).hexdigest() != PAYLOAD:
        raise RuntimeError(f"Unexpected upload bytes or draw order on {game}")
    print(f"PASS mapped and direct payload trace ({len(stream)} bytes)")
    return command


def benchmark(before, after, pairs, pause):
    samples = {}
    for i in range(pairs):
        if i and pause:
            time.sleep(pause)
        results = {}
        for side in ([0, 1] if i % 2 == 0 else [1, 0]):
            rows = subprocess.check_output([*(before, after)[side], "bench"], text=True)
            results[side] = [line.split() for line in rows.splitlines()]
        if len(results[0]) != 3 or len(results[1]) != 3:
            raise RuntimeError("Missing benchmark rows")
        for old, new in zip(results[0], results[1]):
            if old[:2] != new[:2]:
                raise RuntimeError(f"Draw count mismatch {old} vs {new}")
            key = (*old[:2], *old[2:4], *new[2:4])
            samples.setdefault(key, []).append((float(old[4]), float(new[4])))
    for (n, draws, a, b, c, d), values in samples.items():
        x, y = map(statistics.median, zip(*values))
        print(f"{n} submissions, {draws} draws, allocations {a} -> {c}, requested bytes "
              f"{b} -> {d}, median us {x:.3f} -> {y:.3f}, faster {sum(v<u for u,v in values)}/{len(values)}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game", type=Path, default=HERE.parent/"Mu-Linux")
    parser.add_argument("--include", type=Path, required=True,
                        help="Emdawn include directory containing webgpu/webgpu.h")
    parser.add_argument("--wasm", action="store_true", help="compile with em++ and run in Node")
    parser.add_argument("--before", type=Path, help="prepared comparison game tree")
    parser.add_argument("--pairs", type=int, default=0, help="alternate measurement order after checking traces")
    parser.add_argument("--pause", type=float, default=0, help="seconds to sleep between measurement pairs")
    parser.add_argument("--samples", type=Path,
                        help="new CSV file for paced frame-reset samples on Linux (c6776e81 or newer)")
    parser.add_argument("--staging", action="store_true",
                        help="check failure, reordering and teardown of mapped upload buffers on the candidate")
    parser.add_argument("--breakdown", choices=["mapped", "direct"],
                        help="with --samples, split CPU phases and separate mock allocation traffic")
    parser.add_argument("--cycles", type=int, default=24, help="number of frames for --samples")
    parser.add_argument("--interval-ms", type=int, default=1000,
                        help="sleep between frames for --samples, excluding frame cost")
    args = parser.parse_args()
    if args.breakdown and not args.samples:
        parser.error("--breakdown requires --samples")
    if args.samples and (args.wasm or not sys.platform.startswith("linux")):
        parser.error("--samples requires a Linux native build with /proc/self/statm")
    if not 0 < args.cycles < 2**31 or not 0 <= args.interval_ms < 2**31:
        parser.error("expected positive cycles and nonnegative delay in signed int range")
    if args.pairs < 0 or args.pause < 0 or (args.pairs and not args.before):
        parser.error("use nonnegative values and supply --before for paired measurements")
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp).resolve()
        after = build(args, args.game, work/"current", bool(args.samples))
        if args.staging:
            subprocess.run([*after, "staging"], check=True)
        if args.samples:
            with args.samples.open("xb") as output:
                extra = [args.breakdown] if args.breakdown else []
                subprocess.run([*after, str(args.cycles), str(args.interval_ms), *extra], stdout=output, check=True)
        if args.before:
            before = build(args, args.before, work/"before")
            print("Mock device, Wasm runtime time" if args.wasm else "Mock device, native process CPU")
            benchmark(before, after, args.pairs, args.pause)
