#!/usr/bin/env python3
"""Compare full terrain light and flow across two prepared client trees."""
import argparse
import filecmp
import hashlib
import os
from pathlib import Path
import statistics
import subprocess
import tempfile
from check_rigid import compare

HERE = Path(__file__).resolve().parent
# Original c3f370e implementation and its fixed upstream normal calculation.
BASE = {
    "game/terrain/Terrain.cpp": "b4eb75ab53012db03e552b4ea3e2d3febd383567e9005a46c76eb2c5fd52b36f",
    "game/terrain/Terrain_Light.cpp": "64e87c4d7a097a268f56030b0e03df4034de76d8474efe8c05604cfdc7482107",
    "game/terrain/Terrain_Utils.cpp": "b2996d83f50b5380f2c6a6056a887b13d1d100ad01b40b2da92bdda4fc6c270f",
    "game/math/Math_3D.cpp": "05d073372b48df5d7ef68aa207a2f727b43c78e46cfecac0e57640535784ac1a",
    "render/terrain/TerrainFrame.cpp": "afc906128356e9a49a7144c70002d0b2a120bb92ad8177858399c66e5d7d8e96",
    "render/terrain/TerrainDraw.h": "baa72ae111c87f1e122e4cbc5e73fe73567dd55e9fd40ccdd7bfd85e52c7d29f",
    "game/terrain/TowerGrid.h": "641eb47107a0f4e58abd47b90788891152cdf5666e789cbca124508637214633",
    "game/terrain/TowerFloor.h": "bc05d29f0c4faa1c98ea609e8635fb5d27341b357fcab5e6dd147ff0e5b89a86",
    "app/config/UserSettings.h": "cc288cbeb53b425643a6a06caec92dd3f1cfbe2c2121ec9687d29f24ecc743b6"
}


def render(game, out, original, floor=None):
    src = game.resolve() / "client/src"
    if original:
        for name, digest in BASE.items():
            if hashlib.sha256((src/name).read_bytes()).hexdigest() != digest:
                raise ValueError(f"{name} differs from original c3f370e")
    out.mkdir()
    units = [src/name for name in BASE if name.endswith(".cpp")]
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O3", "-ffp-contract=off",
                    "-fno-strict-aliasing", "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections",
                    "-I", src, HERE/"terrain_replay.cpp", *units, "-o", "terrain"], cwd=out, check=True)
    options = ["--floor", floor.resolve()] if floor else []
    subprocess.run(["./terrain", *options], cwd=out, check=True)


def bench(a, b, floor):
    options = ["--bench-floor", floor.resolve()] if floor else ["--bench"]
    times = {a: {}, b: {}}
    for i in range(9):
        for side in ([a, b] if i % 2 == 0 else [b, a]):
            raw = subprocess.check_output(["./terrain", *options], cwd=side, text=True)
            for line in raw.splitlines():
                key, value = line.split()
                times[side].setdefault(key, []).append(float(value))
    print("Median CPU us/grid load" if floor else "Width x Height - light count, median CPU ns/tick")
    for key in times[a]:
        av, bv = (statistics.median(times[s][key]) for s in (a, b))
        print(f"{key:12} {av:9.1f} -> {bv:9.1f}")


def run(args, out):
    a, b = out/"original", out/"current"
    render(args.original, a, True, args.floor)
    render(args.current, b, False, args.floor)
    for group in (0, 64, 128):
        for offset in (3, 7, 24, 45, 54, 60):
            name = f"light-{group + offset:03}.ppm"
            changed, total = compare((a/name).read_bytes(), (b/name).read_bytes())
            print(f"{name}   {changed}/{total}   {changed/total:.5%}")
            if changed*10 >= total:
                raise SystemExit(f"{name} changed by at least 10%")
    size = (a/"terrain.bin").stat().st_size
    if not size or not filecmp.cmp(a/"terrain.bin", b/"terrain.bin", shallow=False):
        raise SystemExit("Mismatch in RGB grids, flow, samples or submitted lights")
    print(f"Matched {size} trace bytes")
    if args.bench:
        bench(a, b, args.floor)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original", type=Path, help="prepared V8.9.0 directory")
    parser.add_argument("current", type=Path, help="prepared candidate directory")
    parser.add_argument("--out", type=Path, help="new directory to retain light maps and traces")
    parser.add_argument("--floor", type=Path, help="replay a staged Floor1.mlt plus flat and random heights")
    parser.add_argument("--bench", action="store_true")
    args = parser.parse_args()
    if args.out:
        args.out.mkdir(parents=True)
        run(args, args.out.resolve())
    else:
        with tempfile.TemporaryDirectory() as work:
            run(args, Path(work))
