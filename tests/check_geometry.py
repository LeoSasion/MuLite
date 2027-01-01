#!/usr/bin/env python3
"""Check serial transforms, skinning inputs and bounds against the V8.9.0 client."""
import argparse
import filecmp
from pathlib import Path
import statistics
import subprocess
import tempfile

from check_pose import UNITS, build, models, restore

SOURCES = (*UNITS, "game/math/Math_LegacyTransforms.cpp",
           "render/entity/Entity_AnimationLegacy.cpp", "render/model/Skinning.cpp")


def compare(args, work):
    assets = (args.game/"client/bin/Client").resolve()
    names = models(assets)
    baseline = restore(args.game, work, args.release)
    before, after = work/"original", work/"current"
    for tree, binary in ((baseline, before), (args.game, after)):
        build(tree, binary, args.sanitize, "geometry.cpp", SOURCES)
        with binary.with_suffix(".bin").open("wb") as trace:
            options = ["--check-reserved"] if binary == after else []
            subprocess.run([binary, *options, *names], cwd=assets, stdout=trace, check=True)
    a, b = before.with_suffix(".bin"), after.with_suffix(".bin")
    if not a.stat().st_size or not filecmp.cmp(a, b, shallow=False):
        raise SystemExit("Mismatch in bounds, vertex, normal or light buffers")
    print(f"Matched {a.stat().st_size} geometry trace bytes")
    if args.bench:
        samples = {}
        for i in range(11):
            for binary in ([before, after] if i % 2 == 0 else [after, before]):
                raw = subprocess.check_output([binary, "--bench", *names], cwd=assets, text=True)
                for line in raw.splitlines():
                    key, value = line.split()
                    samples.setdefault(key, {}).setdefault(binary, []).append(float(value))
        print("Median CPU us/318 models, V8.9.0 and candidate, median paired change")
        for key, data in samples.items():
            x, y = data[before], data[after]
            delta = statistics.median((b/a-1)*100 for a, b in zip(x, y))
            print(f"{key:10} {statistics.median(x):9.1f} {statistics.median(y):9.1f} {delta:+.2f}%")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, help="prepared candidate Mu-Linux tree")
    parser.add_argument("--release", type=Path, help="c3f370e release/ directory for shallow clones")
    options = parser.add_mutually_exclusive_group()
    options.add_argument("--bench", action="store_true")
    options.add_argument("--sanitize", action="store_true")
    with tempfile.TemporaryDirectory() as work:
        compare(parser.parse_args(), Path(work).resolve())
