#!/usr/bin/env python3
"""Exercise real render-state capture, restoration and particle slot reuse."""
import argparse
import os
from pathlib import Path
import statistics
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
UNITS = [
    "game/frame/RenderDerivedState.cpp", "game/frame/RenderFxSnapshots.cpp",
    "game/frame/RenderSnapshots.cpp", "render/effects/Particle_Spawn.cpp",
    "render/ResourceTables.cpp", "globals.cpp",
]


def build(tree, output, sanitize):
    src = tree.resolve() / "client/src"
    flags = (["-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"]
             if sanitize else ["-O3"])
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", *flags,
                    "-fno-strict-aliasing", "-ffunction-sections", "-fdata-sections",
                    "-Wl,--gc-sections", "-I", src, HERE / "derived_state.cpp",
                    *(src / name for name in UNITS), "-o", output], check=True)
    subprocess.run([output], check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, help="prepared game tree")
    parser.add_argument("--before", type=Path, help="optional earlier prepared game tree")
    parser.add_argument("--sanitize", action="store_true")
    parser.add_argument("--bench", action="store_true", help="report median CPU us for capture, spawn and restore")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as temp:
        binaries = []
        for name, tree in [("before", args.before), ("current", args.game)]:
            if tree:
                binary = Path(temp) / name
                build(tree, binary, args.sanitize)
                binaries.append(binary)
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
