#!/usr/bin/env python3
"""Compare GL caster capture, four depth maps and their color composites on Mesa."""
import argparse
from contextlib import ExitStack
import filecmp
import os
from pathlib import Path
import random
import statistics
import subprocess
import tempfile

from check_visual_suite import restore

HERE = Path(__file__).resolve().parent


def build(game, binary, linear=False):
    src = game.resolve() / "client/src"
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O3", "-ffp-contract=off",
                    *(["-DLINEAR_SHADOW_REFERENCE"] if linear else []),
                    "-I", src, HERE/"shadow_gl.cpp", src/"platform/GLFunctions.cpp",
                    src/"render/model/MeshTopology.cpp", src/"rhi/GL/MeshDraw.cpp",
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


def bench_meshes(before, after):
    # Each binary warms its real topology and VAO before timing. Alternate
    # short batches on identical indices without timing the pipes or EGL setup.
    rng = random.Random(67430)
    counts = (1, 4, 16, 32, 64, 128, 512)
    cases = [(mode, n) for mode in (1, 2) for n in counts]
    samples = {key: [] for key in cases}
    with ExitStack() as stack:
        clients = {}
        for binary in (before, after):
            child = stack.enter_context(subprocess.Popen(
                [binary, "--mesh-bench"], text=True, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                env={**os.environ, "LIBGL_ALWAYS_SOFTWARE": "1", "LP_NUM_THREADS": "1"}))
            child.stdout.readline()  # EGL device description
            if child.stdout.readline().strip() != "ready":
                raise SystemExit("Mesh benchmark failed to start")
            clients[binary] = child
        for i in range(154):
            rng.shuffle(cases)
            for mode, count in cases:
                ns = {}
                for binary in ((before, after) if i % 2 else (after, before)):
                    child = clients[binary]
                    print(count, mode, file=child.stdin, flush=True)
                    ns[binary] = float(child.stdout.readline())
                if i >= 3:
                    samples[mode, count].append((ns[after]/ns[before]-1)*100)
    if any(child.returncode for child in clients.values()):
        raise SystemExit("Mesh benchmark failed")
    print("Cached mesh dispatch, median paired wall change and wins (151 pairs)")
    for (mode, count), pairs in samples.items():
        print(f"mode {mode}, {count:3} triangles: {statistics.median(pairs):+.2f}% "
              f"{sum(d < 0 for d in pairs)}/{len(pairs)}")


def run(args, work):
    original = args.original or restore(args.game, work, args.release)
    before, after = work/"original", work/"current"
    for tree, binary in ((original, before), (args.game, after)):
        build(tree, binary, linear=(binary == before))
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
    if args.mesh_bench:
        bench_meshes(before, after)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("game", type=Path, help="prepared Mu-Linux tree")
    group = ap.add_mutually_exclusive_group()
    group.add_argument("--original", type=Path, help="prepared baseline tree")
    group.add_argument("--release", type=Path, help="c3f370e release/ directory for shallow clones")
    ap.add_argument("--bench", action="store_true", help="measure caster CPU only, no GL driver calls")
    ap.add_argument("--mesh-bench", action="store_true", help="time GL mesh shadow capture on warm buffers")
    with tempfile.TemporaryDirectory() as tmp:
        run(ap.parse_args(), Path(tmp).resolve())
