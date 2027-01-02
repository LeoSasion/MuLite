#!/usr/bin/env python3
"""Compare real skill-impact and smoke motion against another prepared tree."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
import time

from check_derived_state import command

HERE = Path(__file__).resolve().parent
MOVE = "render/effects/Particle_Move.cpp"
UNITS = ("render/effects/Effect_Combat.cpp", "render/effects/Particle_Spawn.cpp",
         "game/math/Math_3D.cpp", "game/math/Math_LegacyTransforms.cpp",
         "render/Render_LegacyTransforms.cpp", "render/ResourceTables.cpp", "globals.cpp")


def run(args, tmp):
    compiler = os.environ.get("CXX", "c++")
    flags = ["-std=c++17", "-ffp-contract=off", "-fno-strict-aliasing",
             "-ffunction-sections", "-fdata-sections", "-UNDEBUG"]
    link = ["-Wl,--gc-sections"]
    if args.sanitize:
        flags += ["-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"]
    else:
        flags += ["-O3"]
    if args.node:
        compiler = os.environ.get("EMXX", "em++")
        flags += ["-msimd128", "-msse2", "-DMU_NODE_CLOCK"]
        link += ["-sENVIRONMENT=node", "-sINITIAL_MEMORY=268435456", "-sSTACK_SIZE=4194304",
                 "-sEXIT_RUNTIME=1"]
    else:
        link += ["-no-pie"]
    src = args.game.resolve()/"client/src"
    old = args.before.resolve()/"client/src"
    program = tmp/("motion.js" if args.node else "motion")
    # Reference and control must not warm each other's per-slot caches.
    copies = []
    for name in ("ReferenceParticles", "ControlParticles"):
        obj = tmp/(name+".o")
        subprocess.run([compiler, *flags, "-DMoveParticles="+name, "-I", old,
                        "-c", old/MOVE, "-o", obj], check=True)
        copies.append(obj)
    # Only MoveParticles differs. All linked creators, math, globals and
    # the synthetic height callback are shared by both implementations.
    mover = src/MOVE
    if args.suite == "combat":
        # Count matrix builds only in the candidate movement unit. Spawn
        # and reference calls are outside the probe. Do not time this mode.
        mover = tmp/"probe.o"
        flags += ["-DMU_AUDIT_ROTATIONS"]
        subprocess.run([compiler, *flags, "-DMatrix_BuildFromEuler=AuditRotation", "-I", src,
                        "-c", src/MOVE, "-o", mover], check=True)
    movers = [copies[0], mover, copies[1]] if args.reverse_link else [mover, *copies]
    subprocess.run([compiler, *flags, *link, "-I", src, *movers, HERE/"particle_motion.cpp",
                    *(src/unit for unit in UNITS), "-o", program], check=True)
    if args.suite == "combat":
        print("seed,mode,tick,live,high,created,sparks,primary,blood,smoke,"
              "spark_builds,primary_builds,blood_builds,smoke_builds")
    else:
        print("seed,mode,tick,live,heights,order,reference_ns,candidate_ns,control_ns")
    for i in range(args.seeds):
        if i:
            time.sleep(args.interval_ms/1000)
        output = subprocess.check_output([*command(program), str(args.seed+i), str(args.ticks),
                                          str(args.gap_ms), args.suite], text=True)
        if len(output.splitlines()) != {"original": 11, "lifecycle": 6, "combat": 5, "holes": 6, "reuse": 4, "mixed": 5}[args.suite]*args.ticks:
            raise ValueError("incomplete motion replay")
        print(output, end="", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("--before", type=Path, required=True)
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--node", action="store_true", help="Node SIMD, no per-tick sleep")
    group.add_argument("--sanitize", action="store_true")
    parser.add_argument("--reverse-link", action="store_true")
    parser.add_argument("--suite", choices=("original", "lifecycle", "combat", "holes", "reuse", "mixed"), default="original",
                        help="lifecycle covers refills and clears, combat counts rotation builds, "
                             "holes leaves tail survivors, reuse changes types, speeds and math modes, "
                             "mixed refills five particle families at different loads")
    parser.add_argument("--seed", type=int, default=17)
    parser.add_argument("--seeds", type=int, default=1)
    parser.add_argument("--ticks", type=int, default=52)
    parser.add_argument("--gap-ms", type=int, default=40, help="pause between native ticks")
    parser.add_argument("--interval-ms", type=int, default=3000, help="pause between processes")
    args = parser.parse_args()
    if (min(args.seed, args.seeds, args.ticks)<1 or args.seed+args.seeds>1000000 or
            args.ticks>10000 or not 0<=args.gap_ms<=60000 or args.interval_ms<0):
        parser.error("invalid range, tick count or delay")
    with tempfile.TemporaryDirectory() as work:
        run(args, Path(work))
