#!/usr/bin/env python3
"""Run one packed FX snapshot implementation per Linux process and write CSV.

Use the same seed in a fresh run for each prepared tree. The two retained
capacities are checked directly. RSS and getrusage are process-level estimates.
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("game", type=Path, help="prepared MuLite tree with packed layers")
    ap.add_argument("--rounds", type=int, default=3, help="12 captures per round")
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument("--metadata", action="store_true",
                      help="report fixed pool storage and heap requests before the first capture")
    mode.add_argument("--first-history", action="store_true",
                      help="use two captures per round and report only the first history allocation. "
                           "Use a multiple of four rounds to cover all populations equally")
    mode.add_argument("--reset-cost", action="store_true",
                      help="report capture totals and the cost of releasing both layers after each round")
    ap.add_argument("--seed", type=int, default=95400)
    ap.add_argument("--interval-ms", type=int, default=650)
    ap.add_argument("--scatter", action="store_true", help="permute physical slots without changing occupancy")
    ap.add_argument("--growth", action="store_true",
                    help="also record history faults and check the previous sample in the 12-stage run")
    args = ap.parse_args()
    if args.growth and (args.first_history or args.reset_cost or args.metadata):
        ap.error("--growth requires the 12-stage CSV")
    if not (0 < args.rounds < 2**31 and 0 <= args.interval_ms < 2**31 and 0 <= args.seed < 2**32):
        ap.error("expected positive rounds, a nonnegative interval and an unsigned 32-bit seed")
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp)/"storage"
        defines = (["-DFX_STORAGE_SCATTER"] if args.scatter else []) + (["-DFX_STORAGE_GROWTH"] if args.growth else [])
        subprocess.run([os.environ.get("CXX", "c++"), "-O3", "-std=c++17", "-UNDEBUG", *defines,
                        "-fno-strict-aliasing", "-ffp-contract=off", "-I", args.game/"client/src",
                        Path(__file__).with_name("fx_storage.cpp"), "-o", exe], check=True)
        options = []
        if args.first_history:
            options.append("--first-history")
        elif args.reset_cost:
            options.append("--reset-cost")
        elif args.metadata:
            options.append("--metadata")
        subprocess.run([exe, str(args.rounds), str(args.interval_ms), str(args.seed), *options], check=True)


if __name__ == "__main__":
    main()
