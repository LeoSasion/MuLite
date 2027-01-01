#!/usr/bin/env python3
"""Exercise object insertion and removal on an installed Lost Tower floor."""
import argparse
import hashlib
import os
from pathlib import Path
import statistics
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
BASE = {
    "scenes/Scene_EntityLifecycle.cpp": "3edfcabe8b68f39b17cfddeed7f4ee806daa7d7880844daeb008713a3f733530",
    "scenes/Scene_LegacyHelpers.cpp": "02b074bbdb7509043b7ef2ddf6c343f7deb690df31cec01f620a00746ad2710b",
    "scenes/ObjectRegistry.h": "805739774fbb1ac8a449653adb1c42d312508e425eeb16aa6953ef7693a91c01",
    "scenes/WorldObjects.cpp": "06f6f9711b7b621b824a9c602ae5bfea6d6acbad0249b76a3e5ae016940ddba6",
    "app/core/Legacy_Runtime.cpp": "3f4062ce191eae5016c83b34ddcadb27cdb2ee5b48a9de8681c2b0fc91948d25",
}


def build(game, binary, original):
    src = game.resolve() / "client/src"
    if original:
        for path, digest in BASE.items():
            if hashlib.sha256((src/path).read_bytes()).hexdigest() != digest:
                raise ValueError(f"Expected V8.9.0 {path}")
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O3", "-fno-strict-aliasing",
                    "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections", "-I", src,
                    HERE/"scene_lifetime.cpp", *(src/p for p in BASE if p.endswith(".cpp")),
                    "-o", binary], check=True)


def run(args, work):
    floor = args.floor or args.game/"client/bin/Client/Content/map/04-LostTower/terrain/Floor1.mlt"
    new = work/"current"
    build(args.game, new, False)
    subprocess.run([new, floor, str(args.cycles)], check=True)
    if not args.original:
        return
    old = work/"before"
    build(args.original, old, True)
    subprocess.run([old, floor, str(args.cycles)], check=True)
    results = {old: [], new: []}
    for i in range(args.pairs):
        for exe in ([old, new] if i%2 else [new, old]):
            row = subprocess.check_output([exe, floor, "bench"], text=True)
            results[exe].append(tuple(map(float, row.split())))
    if args.pairs:
        for index, name in enumerate(("install", "remove")):
            a, b = ([row[index] for row in results[exe]] for exe in (old, new))
            print(f"{name} CPU us: {statistics.median(a):.3f} -> {statistics.median(b):.3f}, "
                  f"faster {sum(y<x for x,y in zip(a,b))}/{len(a)}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("--floor", type=Path)
    parser.add_argument("--original", type=Path, help="V8.9.0 tree for optional CPU comparison")
    parser.add_argument("--cycles", type=int, default=30)
    parser.add_argument("--pairs", type=int, default=0)
    options = parser.parse_args()
    if options.cycles <= 0 or options.pairs < 0 or (options.pairs and not options.original):
        parser.error("positive cycles and nonnegative pairs required, timing needs --original")
    with tempfile.TemporaryDirectory() as tmp:
        run(options, Path(tmp).resolve())
