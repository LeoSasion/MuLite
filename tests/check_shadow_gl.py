#!/usr/bin/env python3
"""Compare GL caster capture, four depth maps and their color composites on Mesa."""
import argparse
import filecmp
import os
from pathlib import Path
import statistics
import subprocess
import tempfile

from check_visual_suite import restore

HERE = Path(__file__).resolve().parent


def build(game, binary):
    src = game.resolve() / "client/src"
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O3", "-ffp-contract=off",
                    "-I", src, HERE/"shadow_gl.cpp", src/"platform/GLFunctions.cpp",
                    src/"render/RenderState.cpp", src/"render/world/ShadowLight.cpp",
                    "-l:libEGL.so.1", "-o", binary], check=True)


def bench(before, after):
    samples = {}
    for i in range(16):
        for binary in ((before, after) if i % 2 else (after, before)):
            raw = subprocess.check_output([binary, "--bench"], text=True)
            if i:
                for row in raw.splitlines():
                    key, ns = row.split()
                    samples.setdefault(key, {}).setdefault(binary, []).append(float(ns))
    print("GL mode-count, median CPU ns/capture before and after, median paired change, wins/15")
    for key, data in samples.items():
        x, y = data[before], data[after]
        delta = statistics.median((b/a-1)*100 for a, b in zip(x, y))
        print(f"{key:7} {statistics.median(x):9.1f} {statistics.median(y):9.1f} "
              f"{delta:+.2f}% {sum(b < a for a, b in zip(x, y))}/15")


def run(args, work):
    original = args.original or restore(args.game, work, args.release)
    before, after = work/"original", work/"current"
    for tree, binary in ((original, before), (args.game, after)):
        build(tree, binary)
        subprocess.run([binary, binary.with_suffix(".bin")], check=True,
                       env={**os.environ, "LIBGL_ALWAYS_SOFTWARE": "1",
                            "MESA_SHADER_CACHE_DISABLE": "true", "LP_NUM_THREADS": "2"})
    if filecmp.cmp(before, after, shallow=False):
        raise SystemExit("Identical binaries. Verify the two source trees and include paths")
    a, b = before.with_suffix(".bin"), after.with_suffix(".bin")
    if not a.stat().st_size or not filecmp.cmp(a, b, shallow=False):
        raise SystemExit("Caster, batch, shadow map or compositing mismatch")
    print(f"PASS {a.stat().st_size} equal bytes from both GL implementations")
    if args.bench:
        bench(before, after)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("game", type=Path, help="prepared Mu-Linux tree")
    group = ap.add_mutually_exclusive_group()
    group.add_argument("--original", type=Path, help="prepared baseline tree")
    group.add_argument("--release", type=Path, help="c3f370e release/ directory for shallow clones")
    ap.add_argument("--bench", action="store_true", help="measure caster CPU only, no GL driver calls")
    with tempfile.TemporaryDirectory() as tmp:
        run(ap.parse_args(), Path(tmp).resolve())
