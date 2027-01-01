#!/usr/bin/env python3
"""Compare the native equipment commands and animation inputs against V8.9.0."""
import argparse
from contextlib import ExitStack
import filecmp
from pathlib import Path
import random
import statistics
import subprocess
import tempfile

from check_pose import build
from check_visual_suite import restore

UNITS = ("render/entity/EquipmentVisuals.cpp", "game/frame/RenderInterpolationMath.cpp",
         "game/frame/RenderSnapshots.cpp", "render/Render_LegacyTransforms.cpp",
         "render/model/BMD_SetupRender.cpp", "game/math/Geometry.cpp", "game/math/Math_3D.cpp")


def bench(before, after):
    # Empty and sprite-only draws, then one or three equipped meshes.
    cases = [(0, 1), (3, 1)] + [(m, p) for m in (1, 2) for p in range(3)]
    samples = {key: [] for key in cases}
    rng = random.Random(907218)
    with ExitStack() as stack:
        clients = {name: stack.enter_context(subprocess.Popen(
            [name, "--bench"], text=True, stdin=subprocess.PIPE, stdout=subprocess.PIPE))
            for name in (before, after)}
        for i in range(104):
            rng.shuffle(cases)
            for key in cases:
                times = {}
                for name in ((before, after) if i % 2 else (after, before)):
                    child = clients[name]
                    print(*key, file=child.stdin, flush=True)
                    times[name] = float(child.stdout.readline())
                if i >= 3:
                    samples[key].append((times[before], times[after]))
    if any(child.returncode for child in clients.values()):
        raise SystemExit("Failed to measure equipment passes")
    print("350 actors, caller CPU microseconds per step, median paired change and wins")
    for (mode, phase), pairs in samples.items():
        label = ("none", "one mesh", "three meshes", "sprite")[mode]
        operation = ("capture", "replay", "both")[phase]
        a, b = (statistics.median(v)/1000 for v in zip(*pairs))
        change = statistics.median((y/x-1)*100 for x, y in pairs)
        print(f"{label} {operation} {a:.2f} -> {b:.2f} {change:+.2f}% "
              f"{sum(y < x for x, y in pairs)}/{len(pairs)}")


def run(args, work):
    original = args.original or restore(args.game, work, args.release)
    before, after = work/"original", work/"current"
    for tree, binary in ((original, before), (args.game, after)):
        build(tree, binary, args.sanitize, "equipment_replay.cpp", UNITS)
        subprocess.run([binary, binary.with_suffix(".bin")], check=True)
    a, b = before.with_suffix(".bin"), after.with_suffix(".bin")
    if not a.stat().st_size or not filecmp.cmp(a, b, shallow=False):
        raise SystemExit("Equipment replay mismatch")
    print(f"PASS {a.stat().st_size:,} equal bytes of equipment commands and inputs", flush=True)
    if args.bench:
        bench(before, after)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("game", type=Path, help="prepared Mu-Linux tree")
    ref = ap.add_mutually_exclusive_group()
    ref.add_argument("--original", type=Path, help="prepared reference tree")
    ref.add_argument("--release", type=Path, help="c3f370e release/ directory for shallow clones")
    opt = ap.add_mutually_exclusive_group()
    opt.add_argument("--bench", action="store_true")
    opt.add_argument("--sanitize", action="store_true")
    with tempfile.TemporaryDirectory() as tmp:
        run(ap.parse_args(), Path(tmp).resolve())
