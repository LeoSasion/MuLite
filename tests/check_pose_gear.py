#!/usr/bin/env python3
"""Paced four-frame CPU comparisons with the shipped player skeleton and 20 gear meshes."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from check_geometry import SOURCES
from check_pose import PLAYER

HERE = Path(__file__).resolve().parent


def run(args, program):
    src = args.game.resolve()/"client/src"
    assets = args.game.resolve()/"client/bin/Client"
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O3", "-ffp-contract=off",
                    "-pthread", "-fno-strict-aliasing", "-ffunction-sections", "-fdata-sections",
                    "-Wl,--gc-sections", f"-DPOSE_GEAR={args.interval_ms}", "-I", src,
                    HERE/"pose_batch.cpp", *(src/unit for unit in SOURCES), "-o", program], check=True)
    allowed = sorted(os.sched_getaffinity(0))
    print("cpus,seed,live,frame,order,batch,cpu_ns,prepare_ns,consume_ns,gear_ns,checked_floats")
    for seed in range(args.first, args.first+args.seeds):
        at = seed % len(args.cpus)
        order = args.cpus[at:]+args.cpus[:at]
        for n in (order[::-1] if seed % 2 else order):
            mask = ",".join(map(str, allowed[:n]))
            rows = subprocess.check_output(["taskset", "-c", mask, program, "0", "1", PLAYER, str(seed),
                                            "--gear"], cwd=assets, text=True).splitlines()
            if len(rows) != 40:
                raise ValueError("Incomplete gear replay")
            for row in rows:
                print(n, row, sep=",", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("--first", type=int, default=0)
    parser.add_argument("--seeds", type=int, default=2)
    parser.add_argument("--cpus", type=int, nargs="+", default=[1])
    parser.add_argument("--interval-ms", type=int, default=1500, help="pause after four paired frames")
    args = parser.parse_args()
    if args.first < 0 or args.seeds < 1 or args.first+args.seeds > 1000 or args.interval_ms < 1:
        parser.error("use seeds in 0..999 and a positive interval")
    if min(args.cpus) < 1 or max(args.cpus) > len(os.sched_getaffinity(0)):
        parser.error("requested CPU count exceeds available affinity")
    with tempfile.TemporaryDirectory() as work:
        run(args, Path(work).resolve()/"dressed")
