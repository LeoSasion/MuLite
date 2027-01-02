#!/usr/bin/env python3
"""Compare Skeleton_Transform copies with the same 318 models in randomized order."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
import time

from check_geometry import SOURCES
from check_pose import HERE, models

SOURCE = "render/entity/Entity_AnimationLegacy.cpp"


def run(args, work):
    src = args.game.resolve()/"client/src"
    assets = args.game.resolve()/"client/bin/Client"
    old = args.before.resolve()/"client/src"
    inputs = models(assets)
    flags = ["-std=c++17", "-pthread", "-ffp-contract=off", "-fno-strict-aliasing",
             "-ffunction-sections", "-fdata-sections", "-UNDEBUG"]
    if args.sanitize:
        flags += ["-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"]
    else:
        flags += ["-O3"]
    binary = work/("pair.js" if args.node else "pair")
    link = ["-Wl,--gc-sections"]
    launch = []
    if args.node:
        cxx = os.environ.get("EMXX", "em++")
        flags += ["-msimd128", "-msse2", "-fsigned-char"]
        link += ["-sNODERAWFS=1", "-sENVIRONMENT=node", "-sEXIT_RUNTIME=1",
                 "-sINITIAL_MEMORY=268435456", "-sSTACK_SIZE=4194304"]
        launch = [os.environ.get("NODE", "node"), "--no-liftoff", "--no-wasm-lazy-compilation",
                  "--single-threaded"]
    else:
        cxx = os.environ.get("CXX", "c++")
        link += ["-no-pie"]
    # Only this unit differs. The model loader, capture code, math and
    # scratch buffers are shared. An extra old copy measures control drift.
    copies = []
    for prefix in ("Reference", "Control", ""):
        root = old if prefix else src
        path = work/((prefix or "candidate")+".o")
        exports = ("Calc_RenderObject", "Skeleton_Transform", "CIsin", "Screen_ToGLx", "Screen_ToGLy")
        defines = [f"-D{name}={prefix}{name}" for name in exports] if prefix else []
        subprocess.run([cxx, *flags, *defines, "-I", root, "-c", root/SOURCE, "-o", path], check=True)
        copies.append(path)
    reference, control, candidate = copies
    pair = [reference, candidate] if args.reverse_link else [candidate, reference]
    subprocess.run([cxx, *flags, *link, "-I", src, *pair, control, HERE/"geometry_pair.cpp",
                    *(src/unit for unit in SOURCES if unit != SOURCE), "-o", binary], check=True)
    print("seed,flags,frame,order,reference_ns,candidate_ns,control_ns")
    for i in range(args.seeds):
        if i:
            time.sleep(args.interval_ms/1000)
        output = subprocess.check_output([*launch, binary, str(args.seed+i), str(args.frames),
                                          str(0 if args.node else args.gap_ms), *inputs],
                                         cwd=assets, text=True)
        if len(output.splitlines()) != 5*args.frames:
            raise ValueError("incomplete geometry replay")
        print(output, end="", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("--before", type=Path, required=True)
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--node", action="store_true", help="Node SIMD elapsed time, no per-frame sleep")
    group.add_argument("--sanitize", action="store_true")
    parser.add_argument("--reverse-link", action="store_true")
    parser.add_argument("--seed", type=int, default=7)
    parser.add_argument("--seeds", type=int, default=1)
    parser.add_argument("--frames", type=int, default=25)
    parser.add_argument("--gap-ms", type=int, default=85, help="native pause after three timed calls")
    parser.add_argument("--interval-ms", type=int, default=5000, help="pause between processes")
    args = parser.parse_args()
    if (min(args.seed, args.seeds, args.frames) < 1 or args.seed+args.seeds > 1000000 or
            args.frames > 10000 or min(args.gap_ms, args.interval_ms) < 0 or
            max(args.gap_ms, args.interval_ms) > 60000):
        parser.error("invalid seed range, frame count or interval")
    with tempfile.TemporaryDirectory() as folder:
        run(args, Path(folder).resolve())
