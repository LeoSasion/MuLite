#!/usr/bin/env python3
"""Replay the resident mesh lighting guard using real transformed BMD normals."""
import argparse
import filecmp
from pathlib import Path
import statistics
import subprocess
import tempfile

from check_pose import UNITS, build, models, restore

SKIN = "client/src/render/model/Skinning.cpp"


def replay(assets, names, before, after, bench):
    for binary in (before, after):
        with binary.with_suffix(".bin").open("wb") as trace:
            subprocess.run([binary, *names], cwd=assets, stdout=trace, check=True)
    a, b = before.with_suffix(".bin"), after.with_suffix(".bin")
    if not a.stat().st_size or not filecmp.cmp(a, b, shallow=False):
        raise SystemExit("Mismatch in mesh lighting or resident draw eligibility")
    print(f"Matched {a.stat().st_size} lighting and decision trace bytes")
    if not bench:
        return
    if filecmp.cmp(before, after, shallow=False):
        raise SystemExit("No distinct candidate executable to benchmark")
    samples = {}
    for i in range(11):
        for binary in ([before, after] if i % 2 == 0 else [after, before]):
            raw = subprocess.check_output([binary, "--bench", *names], cwd=assets, text=True)
            for line in raw.splitlines():
                key, value = line.split()
                samples.setdefault(key, {}).setdefault(binary, []).append(float(value))
    print("Median CPU us/model catalog, V8.9.0 guard vs candidate, paired change")
    for key, data in samples.items():
        x, y = data[before], data[after]
        delta = statistics.median((b/a-1)*100 for a, b in zip(x, y))
        wins = sum(b < a for a, b in zip(x, y))
        print(f"{key:10} {statistics.median(x):9.3f} {statistics.median(y):9.3f} {delta:+.2f}% ({wins}/{len(x)})")


def compare(args, work):
    assets = (args.game/"client/bin/Client").resolve()
    names = models(assets)
    baseline = restore(args.game, work, args.release)
    before, after = work/"original", work/"current"
    if args.bench and filecmp.cmp(baseline/SKIN, args.game/SKIN, shallow=False):
        raise SystemExit("No change to Skinning.cpp")
    # Use the same model loader and transform path, changing only Skinning.cpp.
    for tree, binary in ((baseline, before), (args.game, after)):
        units = (*UNITS, "render/entity/Entity_AnimationLegacy.cpp", (tree/SKIN).resolve())
        build(args.game, binary, args.sanitize, "light_matches.cpp", units)
    replay(assets, names, before, after, args.bench)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, help="prepared candidate Mu-Linux tree")
    parser.add_argument("--release", type=Path, help="c3f370e release/ directory for shallow clones")
    options = parser.add_mutually_exclusive_group()
    options.add_argument("--bench", action="store_true")
    options.add_argument("--sanitize", action="store_true")
    with tempfile.TemporaryDirectory() as work:
        compare(parser.parse_args(), Path(work).resolve())
