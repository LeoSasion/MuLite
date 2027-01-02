#!/usr/bin/env python3
"""Replay real impact allocators including the exact point of pool exhaustion."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
import time

from check_derived_state import command
from check_particle_motion import UNITS

HERE = Path(__file__).resolve().parent
OTHER = ("Effect_SpawnBombRing", "ItemDrop_RenderGroundWeapon", "FUN_00466300", "FUN_0046b980", "CreateBlood")


def build(args, tmp):
    compiler = os.environ.get("EMXX", "em++") if args.node else os.environ.get("CXX", "c++")
    flags = ["-std=c++17", "-fno-strict-aliasing", "-ffp-contract=off", "-UNDEBUG",
             "-ffunction-sections", "-fdata-sections"]
    if args.sanitize:
        flags += ["-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"]
    else:
        flags += ["-O3"]
    if args.node:
        flags += ["-msimd128", "-msse2"]
    pairs = []
    for name, tree in (("old", args.before), ("curr", args.game), ("copy", args.before)):
        source = tree/"client/src"
        rename = ["-DParticle_Spawn="+name+"Spawn", "-Dg_ParticleFreeHint="+name+"Hint",
                  "-DEffect_SkillImpactBurst="+name+"Burst", *["-D"+s+"="+name+s for s in OTHER]]
        pair = []
        for unit in UNITS[:2]:
            obj = tmp/(name+Path(unit).stem+".o")
            subprocess.run([compiler, *flags, *rename, "-I", source, "-c", source/unit, "-o", obj], check=True)
            pair.append(obj)
        pairs.append(pair)
    if args.reverse_link:
        pairs[0], pairs[1] = pairs[1], pairs[0]
    program = tmp/("hits.js" if args.node else "hits")
    src = args.game/"client/src"
    link = ["-sENVIRONMENT=node", "-sINITIAL_MEMORY=268435456", "-sSTACK_SIZE=4194304",
            "-sEXIT_RUNTIME=1"] if args.node else ["-no-pie"]
    subprocess.run([compiler, *flags, "-Wl,--gc-sections", *link, "-I", src,
                    *(o for pair in pairs for o in pair), HERE/"impact_spawn.cpp",
                    *(src/unit for unit in UNITS[2:]), "-o", program], check=True)
    return program


def run(args, tmp):
    program = build(args, tmp)
    print("seed,mode,round,births,order,reference_ns,candidate_ns,control_ns")
    for i in range(args.seeds):
        if i:
            time.sleep(args.interval_ms/1000)
        out = subprocess.check_output([*command(program), str(args.seed+i), str(args.rounds),
                                       str(args.gap_ms)], text=True)
        if len(out.splitlines()) != args.rounds*9:
            raise ValueError("Incomplete impact replay")
        print(out, end="", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("--before", type=Path, required=True)
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--node", action="store_true", help="Wasm SIMD without per-tick pauses")
    group.add_argument("--sanitize", action="store_true")
    parser.add_argument("--reverse-link", action="store_true")
    parser.add_argument("--seed", type=int, default=97)
    parser.add_argument("--seeds", type=int, default=1)
    parser.add_argument("--rounds", type=int, default=24)
    parser.add_argument("--gap-ms", type=int, default=50)
    parser.add_argument("--interval-ms", type=int, default=3000)
    args = parser.parse_args()
    if (args.seed < 0 or args.seeds < 1 or args.seed+args.seeds > 1000000 or
            not 1 <= args.rounds <= 10000 or not 0 <= args.gap_ms <= 60000 or args.interval_ms < 0):
        parser.error("invalid seed range, sample count or delay")
    with tempfile.TemporaryDirectory() as tmp:
        run(args, Path(tmp))
