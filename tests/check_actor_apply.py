#!/usr/bin/env python3
"""Paired CPU timing of two actor interpolation implementations in one Linux process.

Use check_actor_interpolation.py first for the complete per-revision byte comparison.
Only interpolation and snapshots differ here. The candidate supplies the guard,
FX pool, globals and resources for both, using the same empty FX input.
"""
import argparse
import csv
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import time

from check_render_owners import HERE, UNITS

PAIR = ("game/frame/RenderInterpolation.cpp", "game/frame/RenderSnapshots.cpp")


def build(tree, work, flags, reference):
    src = tree.resolve()/"client/src"
    objects = []
    definitions = []
    if reference:
        # Keep the reference's history and camera state private. Its snapshot
        # and interpolation units must also call one another under these names.
        names = set()
        for unit in PAIR:
            header = (src/unit).with_suffix(".h").read_text()
            names.update(re.findall(r"\bRender(?:Interpolation|Snapshots)_\w+\b", header))
        definitions = [f"-D{name}=Before{name[6:]}" for name in sorted(names)]
    for unit in (PAIR if reference else (*UNITS, HERE/"actor_interpolation.cpp")):
        source = src/unit
        obj = work/(("before-" if reference else "")+source.stem+".o")
        subprocess.run([*flags, *definitions, "-I", src, "-c", source, "-o", obj], check=True)
        objects.append(obj)
    return objects


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("game", type=Path)
    ap.add_argument("--before", type=Path, required=True, help="prepared reference with compatible frame interfaces")
    ap.add_argument("--pairs", type=int, default=4)
    ap.add_argument("--seed", type=int, default=9301)
    ap.add_argument("--interval-ms", type=int, default=1000)
    ap.add_argument("--capture", action="store_true",
                    help="also time BeginStep + EndStep, excluding changes to the live input")
    ap.add_argument("--median", action="store_true",
                    help="use the median thread CPU time of 17 steps instead of mean process CPU time")
    args = ap.parse_args()
    if args.pairs < 1 or args.seed < 0 or args.seed+args.pairs > 10000 or args.interval_ms < 0:
        ap.error("use a positive pair count, seeds in 0..9999 and a nonnegative interval")
    cxx = os.environ.get("CXX", "c++")
    flags = [cxx, "-std=c++17", "-O3", "-ffp-contract=off", "-fno-strict-aliasing",
             "-ffunction-sections", "-fdata-sections", "-DACTOR_COMPARE_APPLY"]
    if args.capture:
        flags.append("-DACTOR_COMPARE_CAPTURE")
    if args.median:
        flags.append("-DACTOR_COMPARE_MEDIAN")
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp).resolve()
        old = build(args.before, work, flags, True)
        new = build(args.game, work, flags, False)
        for name, group in (("A", old+new), ("B", new+old)):
            subprocess.run([cxx, "-Wl,--gc-sections", *group, "-o", work/name], check=True)
        out = csv.writer(sys.stdout, lineterminator="\n")
        fields = ("profile", "old_us", "new_us")
        if args.capture:
            fields += ("old_capture_us", "new_capture_us")
        out.writerow(("seed", "layout", *fields))
        for i in range(args.pairs):
            link = "ABBA"[i % 4]
            seed = args.seed+i
            rows = subprocess.check_output([work/link, str(seed)], text=True).splitlines()
            if sorted(line.split(",")[0] for line in rows) != list("012345"):
                raise SystemExit("Incomplete paired trace")
            for row in csv.reader(rows):
                if len(row) != len(fields):
                    raise SystemExit("Incomplete paired sample")
                out.writerow((seed, link, *row))
            sys.stdout.flush()
            if i+1 < args.pairs:
                time.sleep(args.interval_ms/1000)


if __name__ == "__main__":
    main()
