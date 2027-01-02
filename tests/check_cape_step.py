#!/usr/bin/env python3
"""Compare the paladin's complete cloth state after each paired simulation step."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
import time

from check_derived_state import command
from check_pose import build, PLAYER

SOURCE = Path(__file__).with_name("cape_step.cpp")


def compile_solver(args, work):
    compiler = os.environ.get("EMXX", "em++") if args.node else os.environ.get("CXX", "c++")
    flags = ["-std=c++17", "-ffp-contract=off", "-fno-strict-aliasing", "-UNDEBUG"]
    if args.sanitize:
        flags += ["-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"]
    else:
        flags += ["-O3"]
    if args.node:
        flags += ["-msimd128", "-msse2"]
    objects = []
    for name, tree in (("baseline", args.before), ("candidate", args.game), ("control", args.before)):
        obj = work/(name+".o")
        subprocess.run([compiler, *flags, "-I", tree/"client/src", "-DPaladinCape=Cape"+name,
                        "-DCAPE_KERNEL="+name, "-c", SOURCE, "-o", obj], check=True)
        objects.append(obj)
    if args.reverse_link:
        objects[0], objects[1] = objects[1], objects[0]
    program = work/("replay.js" if args.node else "replay")
    link = ["-sENVIRONMENT=node", "-sSTACK_SIZE=1048576", "-sEXIT_RUNTIME=1"] if args.node else ["-no-pie"]
    subprocess.run([compiler, *flags, "-I", args.game/"client/src", *objects, SOURCE, *link, "-o", program],
                   check=True)
    return program


def run(args, work):
    # Both native and Node consume exactly the same 26-float frames.
    generator = work/"input"
    build(args.game, generator, False, source="cape_frames.cpp")
    program = compile_solver(args, work)
    print("seed,scene,tick,reset,order,reference_ns,candidate_ns,control_ns")
    for i in range(args.seeds):
        if i:
            time.sleep(args.interval_ms/1000)
        seed = str(args.seed+i)
        with tempfile.TemporaryFile(dir=work) as data:
            subprocess.run([generator, args.game.resolve()/"client/bin/Client"/PLAYER, seed, str(args.ticks)],
                           stdout=data, check=True)
            if data.tell() != 5*args.ticks*26*4:
                raise ValueError("Incomplete pose input")
            data.seek(0)
            output = subprocess.check_output([*command(program), seed, str(args.ticks), str(args.gap_ms)],
                                             stdin=data, text=True)
        if len(output.splitlines()) != 5*args.ticks:
            raise ValueError("Incomplete cape replay")
        print(output, end="", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("--before", type=Path, required=True)
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--sanitize", action="store_true", help="instrument all three native cloth solvers")
    group.add_argument("--node", action="store_true", help="Wasm SIMD, no per-step delay")
    parser.add_argument("--reverse-link", action="store_true")
    parser.add_argument("--seed", type=int, default=20)
    parser.add_argument("--seeds", type=int, default=1)
    parser.add_argument("--ticks", type=int, default=192)
    parser.add_argument("--gap-ms", type=int, default=40)
    parser.add_argument("--interval-ms", type=int, default=3000)
    args = parser.parse_args()
    if (args.seed < 0 or args.seeds < 1 or args.seed+args.seeds > 10000 or
            not 1 <= args.ticks <= 10000 or not 0 <= args.gap_ms <= 60000 or args.interval_ms < 0):
        parser.error("invalid seed range, ticks or delay")
    with tempfile.TemporaryDirectory() as tmp:
        run(args, Path(tmp).resolve())
