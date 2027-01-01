#!/usr/bin/env python3
"""Compare GL chrome, resident/CPU fallback, and interleaved GUI draws on Mesa."""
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
from check_pose import models

HERE = Path(__file__).resolve().parent
ENV = {**os.environ, "LIBGL_ALWAYS_SOFTWARE": "1", "LP_NUM_THREADS": "1"}


def build(tree, binary):
    src = tree.resolve() / "client/src"
    units = ("platform/GLFunctions", "render/BufferedDraw", "render/RenderState",
             "render/model/MeshTopology", "render/model/Skinning", "rhi/GL/MeshDraw",
             "rhi/GL/Skinning", "rhi/GL/BufferedDraw", "rhi/GL/FragmentPipeline")
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O3", "-ffp-contract=off",
                    "-fno-strict-aliasing", "-I", src, HERE/"chrome_gl.cpp",
                    *(src/(name + ".cpp") for name in units), "-l:libEGL.so.1", "-o", binary],
                   check=True)


def compare(before, after):
    reports = []
    for binary in (before, after):
        raw = subprocess.check_output([binary, binary.with_suffix(".bin")], text=True,
                                      env={**ENV, "MESA_SHADER_CACHE_DISABLE": "true"})
        print(raw, end="")
        rows = [line.split() for line in raw.splitlines()]
        warm = [(int(row[1]), int(row[2])) for row in rows if row[0] == "warm"]
        reports.append((warm, int(rows[-1][1]), int(rows[-1][3])))
    a, b = before.with_suffix(".bin"), after.with_suffix(".bin")
    if not a.stat().st_size or not filecmp.cmp(a, b, shallow=False):
        raise SystemExit("GL chrome pixel or current attribute mismatch")
    (old, draws, total), (new, new_draws, new_total) = reports
    if not old or old != [(n, n*64) for n, _ in new] or any(b != 16+n*8 for n, b in new):
        raise SystemExit("Unexpected warm chrome stream size")
    if not draws or draws != new_draws or new_total >= total:
        raise SystemExit("Unexpected draw or upload totals")
    print(f"PASS {a.stat().st_size:,} equal bytes, {draws} draws, {total:,} -> {new_total:,} logical bytes")


def bench(before, after, raster=False):
    pairs = 31 if raster else 151
    cases = [4, 17, 90, 256, 512]
    samples = {count: [] for count in cases}
    rng = random.Random(909220)
    with ExitStack() as stack:
        clients = {}
        for binary in (before, after):
            child = stack.enter_context(subprocess.Popen(
                [binary, "--raster" if raster else "--bench"], text=True, env=ENV,
                stdin=subprocess.PIPE, stdout=subprocess.PIPE))
            child.stdout.readline()  # renderer
            if child.stdout.readline().strip() != "ready":
                raise SystemExit("Chrome benchmark failed to start")
            clients[binary] = child
        for i in range(pairs + 2):
            rng.shuffle(cases)
            for count in cases:
                ns = {}
                for binary in ((before, after) if i % 2 else (after, before)):
                    child = clients[binary]
                    print(count, file=child.stdin, flush=True)
                    ns[binary] = tuple(map(float, child.stdout.readline().split()))
                if i >= 2:
                    samples[count].append((ns[before], ns[after]))
    if any(child.returncode for child in clients.values()):
        raise SystemExit("Chrome benchmark failed")
    for i, kind in enumerate(("wall", "caller thread CPU")):
        print(f"Mesa {kind} ns/draw", "192x192 RGBA8" if raster else "rasterizer discard")
        for count, values in samples.items():
            timings = [(a[i], b[i]) for a, b in values]
            left, right = map(statistics.median, zip(*timings))
            delta = statistics.median((b/a - 1)*100 for a, b in timings)
            print(f"{count:3} triangles: {left:.1f} -> {right:.1f}, {delta:+.2f}% "
                  f"{sum(b < a for a, b in timings)}/{len(timings)}")


def run(args, work):
    original = args.original or restore(args.game, work, args.release)
    before, after = work/"original", work/"current"
    for tree, binary in ((original, before), (args.game, after)):
        build(tree, binary)
    compare(before, after)
    if args.catalog:
        assets = (args.game/"client/bin/Client").resolve()
        names = models(assets)
        logs = []
        for binary, hits in [(before, 0), (after, 570)]:
            output = binary.with_suffix(".catalog")
            logs.append(output)
            raw = subprocess.check_output([binary, output, *names], cwd=assets, text=True, env=ENV)
            print(raw, end="")
            words = raw.splitlines()[-1].split()
            if int(words[10]) != hits or int(words[13]) != (49574*8+16*hits if hits else 49574*64):
                raise SystemExit("Unexpected chrome uploads for the release catalog")
        if not filecmp.cmp(*logs, shallow=False):
            raise SystemExit("Catalog chrome replay mismatch")
        print(f"PASS {logs[0].stat().st_size:,} equal bytes across all released meshes")
    if args.stress:
        subprocess.run([after, "--stress"], check=True, env=ENV)
    if args.bench:
        bench(before, after)
        bench(before, after, True)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("game", type=Path, help="prepared Mu-Linux tree")
    group = ap.add_mutually_exclusive_group()
    group.add_argument("--original", type=Path, help="prepared pre-optimization tree")
    group.add_argument("--release", type=Path, help="c3f370e release/ directory for shallow clones")
    ap.add_argument("--catalog", action="store_true", help="replay all 318 installed models")
    ap.add_argument("--stress", action="store_true", help="stress topology invalidation and context recreation")
    ap.add_argument("--bench", action="store_true", help="paired Mesa draws with and without rasterization")
    with tempfile.TemporaryDirectory() as tmp:
        run(ap.parse_args(), Path(tmp).resolve())
