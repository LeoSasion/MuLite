#!/usr/bin/env python3
"""Compare serial and batched CPU animation on restricted sets of Linux CPUs."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from check_pose import PLAYER, UNITS, models

HERE = Path(__file__).resolve().parent
TRACE = """#include <chrono>
namespace DispatchTrace {
inline long long now() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
struct alignas(64) Job { long long begin, end; };
struct Sample {
    long long dispatch, mainDone, join;
    Job workers[3];
};
inline Sample sample{};
inline void reset() { sample={}; }
}
"""


def instrument(src, temp):
    header = Path("render/TransformWorkers.h")
    data = (src / header).read_text()
    # Publish under the original mutex. Each worker writes a disjoint
    # cache line, read only after the main thread has joined the jobs.
    changes = [
        ("namespace TransformWorkers {", TRACE + "namespace TransformWorkers {"),
        ("pending_ = count_;", "DispatchTrace::sample.dispatch=DispatchTrace::now(); pending_ = count_;"),
        ("work(context, 0, size / (count_ + 1));",
         "work(context, 0, size / (count_ + 1)); DispatchTrace::sample.mainDone=DispatchTrace::now();"),
        ("done_.wait(lock, [this] { return pending_ == 0; });",
         "done_.wait(lock, [this] { return pending_ == 0; }); DispatchTrace::sample.join=DispatchTrace::now();"),
        ("work(context, begin, end);", """auto& trace=DispatchTrace::sample.workers[id];
            trace.begin=DispatchTrace::now();
            work(context, begin, end);
            trace.end=DispatchTrace::now();"""),
    ]
    for old, new in changes:
        if data.count(old) != 1:
            raise ValueError(f"Update the timing fixture for {old}")
        data = data.replace(old, new)
    (temp / header).parent.mkdir()
    (temp / header).write_text(data)


def build(src, tmp, gap):
    common = [os.environ.get("CXX", "c++"), "-std=c++17", "-O3", "-ffp-contract=off",
              "-pthread", "-fno-strict-aliasing", "-ffunction-sections", "-fdata-sections",
              "-Wl,--gc-sections", f"-DPOSE_DISPATCH={gap}"]
    for probe in (0, 1):
        extra = ["-I", tmp, "-DPOSE_DISPATCH_TRACE"] if probe else []
        subprocess.run([*common, *extra, "-I", src, HERE/"pose_batch.cpp",
                        *(src/unit for unit in UNITS), "-o", tmp/str(probe)], check=True)


def run(tmp, assets, cpus, first, count):
    print("cpus,trace,seed,live,order,batch,cpu_ns,prepare_ns,consume_ns,"
          "launch_ns,main_ns,wait_ns,last_start_ns,longest_worker_ns")
    cases = [(n, p) for n in cpus for p in (0, 1)]
    allowed = sorted(os.sched_getaffinity(0))
    for seed in range(first, first+count):
        at = (seed//2) % len(cases)
        order = cases[at:] + cases[:at]
        for n, probe in (order[::-1] if seed % 2 else order):
            mask = ",".join(map(str, allowed[-n:]))
            rows = subprocess.check_output(["taskset", "-c", mask, tmp/str(probe), "0", "1", PLAYER,
                                            str(seed), "--dispatch"], cwd=assets, text=True).splitlines()
            if len(rows) != 18:
                raise ValueError("Incomplete dispatch sample")
            for row in rows:
                print(n, probe, row, sep=",", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("--first", type=int, default=0)
    parser.add_argument("--seeds", type=int, default=2)
    parser.add_argument("--cpus", type=int, nargs="+", default=[1])
    parser.add_argument("--interval-ms", type=int, default=1000, help="pause after each serial/batch pair")
    args = parser.parse_args()
    if args.first < 0 or args.seeds < 1 or args.first+args.seeds > 1000 or args.interval_ms < 1:
        parser.error("use seeds in 0..999 and a positive interval")
    if min(args.cpus) < 1 or max(args.cpus) > len(os.sched_getaffinity(0)):
        parser.error("CPU selection exceeds the current affinity mask")
    assets = args.game.resolve()/"client/bin/Client"
    models(assets)
    src = args.game.resolve()/"client/src"
    with tempfile.TemporaryDirectory() as path:
        tmp = Path(path)
        instrument(src, tmp)
        build(src, tmp, args.interval_ms)
        run(tmp, assets, args.cpus, args.first, args.seeds)


if __name__ == "__main__":
    main()
