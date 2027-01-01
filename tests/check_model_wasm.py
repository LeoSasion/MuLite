#!/usr/bin/env python3
"""Compare shipped model poses, geometry and lighting in wasm32 SIMD under Node."""
import argparse
import filecmp
import os
from pathlib import Path
import subprocess
import tempfile

from check_pose import HERE, models, restore
from check_geometry import SOURCES

TRACES = {"pose": 30418357, "geometry": 32050432, "light_matches": 261192}


def replay(tree, folder, assets, names, *, check_reserved=False):
    src = tree.resolve() / "client/src"
    folder.mkdir()
    cxx = [os.environ.get("EMXX", "em++"), "-std=c++17", "-O3", "-UNDEBUG",
           "-msimd128", "-msse2", "-pthread", "-fsigned-char", "-fno-strict-aliasing",
           "-ffp-contract=off", "-I", src]
    # Keep the two sets of objects separate. Use one model loader per tree.
    subprocess.run([*cxx, "-c", *(src/name for name in SOURCES)], cwd=folder, check=True)
    objects = [folder/Path(name).with_suffix(".o").name for name in SOURCES]
    for unit in TRACES:
        js = folder/(unit + ".js")
        subprocess.run([*cxx, "-sNODERAWFS=1", "-sENVIRONMENT=node", "-sEXIT_RUNTIME=1",
                        "-sINITIAL_MEMORY=268435456", "-sSTACK_SIZE=2097152",
                        HERE/(unit + ".cpp"), *objects, "-o", js], cwd=folder, check=True)
        with js.with_suffix(".bin").open("wb") as trace:
            options = ["--check-reserved"] if check_reserved and unit == "geometry" else []
            subprocess.run([os.environ.get("NODE", "node"), js, *options, *names], cwd=assets,
                           stdout=trace, check=True)


def run(game, baseline, work):
    assets = (game/"client/bin/Client").resolve()
    names = models(assets)
    old, new = work/"original", work/"current"
    replay(baseline, old, assets, names)
    replay(game, new, assets, names, check_reserved=True)
    for unit, size in TRACES.items():
        wasm = unit + ".wasm"
        if filecmp.cmp(old/wasm, new/wasm, shallow=False):
            raise SystemExit(f"Identical {wasm} binaries, check sources")
        a, b = old/(unit + ".bin"), new/(unit + ".bin")
        if a.stat().st_size != size or not filecmp.cmp(a, b, shallow=False):
            raise SystemExit(f"Mismatch in wasm32 {unit} trace")
        print(f"PASS {unit} matched {size} wasm32 SIMD trace bytes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, help="prepared Mu-Linux tree")
    parser.add_argument("--release", type=Path, help="c3f370e release/ for shallow clones")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp).resolve()
        run(args.game, restore(args.game, work, args.release), work)
