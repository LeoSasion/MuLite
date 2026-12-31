#!/usr/bin/env python3
"""Compare all shipped MLB1 tracks with the pinned V8.9.0 pose implementation."""
import argparse
import filecmp
import hashlib
import json
import os
from pathlib import Path
import statistics
import subprocess
import tempfile

from check_visual_suite import restore, ROOT

HERE = Path(__file__).resolve().parent
PLAYER = "Content/player/base/player.bmd"
UNITS = ("game/entity/ObjectPose.cpp", "render/Render_LegacyTransforms.cpp",
         "game/math/Geometry.cpp", "game/math/Math_3D.cpp", "render/model/BMD_Load.cpp",
         "globals.cpp", "render/ResourceTables.cpp")


def build(tree, output, sanitize, source="pose.cpp", units=UNITS):
    src = tree.resolve() / "client/src"
    flags = (["-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"]
             if sanitize else ["-O3"])
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", *flags, "-ffp-contract=off",
                    "-fno-strict-aliasing", "-ffunction-sections", "-fdata-sections",
                    "-Wl,--gc-sections", "-I", src, HERE/source,
                    *(src/name for name in units), "-o", output], check=True)


def models(assets):
    files = json.loads((ROOT/"release/client.json").read_bytes())
    names = sorted(name for name in files if name.lower().endswith(".bmd"))
    if len(names) != 318 or PLAYER not in names:
        raise ValueError("Expected the V8.9.0 catalog of 318 models")
    for name in names:
        data = (assets/name).read_bytes()
        blob = hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()
        if [len(data), blob] != files[name]:
            raise ValueError(f"Unexpected model input {name}")
    return names


def bench(assets, before, after):
    samples = {}
    for i in range(11):
        for binary in ([before, after] if i % 2 == 0 else [after, before]):
            raw = subprocess.check_output([binary, "--bench", PLAYER], cwd=assets, text=True)
            for line in raw.splitlines():
                key, value = line.split()
                samples.setdefault(key, {}).setdefault(binary, []).append(float(value))
    print("Median CPU ns/pose, V8.9.0 and candidate, median paired change")
    for key, data in samples.items():
        x, y = data[before], data[after]
        delta = statistics.median((b/a - 1)*100 for a, b in zip(x, y))
        print(f"{key:10} {statistics.median(x):9.1f} {statistics.median(y):9.1f} {delta:+.2f}%")


def run(args, work):
    assets = (args.game/"client/bin/Client").resolve()
    names = models(assets)
    baseline = restore(args.game, work, args.release)
    before, after = work/"original", work/"current"
    for tree, binary in ((baseline, before), (args.game, after)):
        build(tree, binary, args.sanitize)
        with binary.with_suffix(".bin").open("wb") as trace:
            subprocess.run([binary, *names], cwd=assets, stdout=trace, check=True)
    a, b = before.with_suffix(".bin"), after.with_suffix(".bin")
    if not a.stat().st_size or not filecmp.cmp(a, b, shallow=False):
        raise SystemExit("Mismatch in transforms, quaternions or animation state")
    print(f"Matched {a.stat().st_size} pose trace bytes")
    if args.bench:
        bench(assets, before, after)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, help="prepared candidate Mu-Linux tree")
    parser.add_argument("--release", type=Path, help="c3f370e release/ directory for shallow clones")
    options = parser.add_mutually_exclusive_group()
    options.add_argument("--bench", action="store_true")
    options.add_argument("--sanitize", action="store_true")
    with tempfile.TemporaryDirectory() as work:
        run(parser.parse_args(), Path(work).resolve())
