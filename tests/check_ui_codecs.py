#!/usr/bin/env python3
"""Verify every shipped OZT and every UI OZJ using the pinned V8.9.0 decoder."""
import argparse
import filecmp
import hashlib
import os
from pathlib import Path
import statistics
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent/"tools"))
from stage_client import load_manifest, checked_bytes

CODEC = Path("render/Texture/ImageCodec.cpp")
DIGEST = "bc260137eea1043070945360a099a784a4ad6286fd09b031bf6becfa783bef7c"


def run(args, work):
    game = args.game.resolve()
    assets = (args.assets or game/"client/bin/Client").resolve()
    if args.original:
        original = args.original.resolve()
    else:
        from check_visual_suite import restore
        original = restore(game, work, args.release)
    baseline = original/"client/src"
    if hashlib.sha256((baseline/CODEC).read_bytes()).hexdigest() != DIGEST:
        raise ValueError("Expected original c3f370e ImageCodec.cpp")
    groups = {"UI": [], "UI-OZT": [], "OZT": []}
    for name, expected in load_manifest().items():
        ui = name.startswith("Content/ui/")
        ozt = name.lower().endswith(".ozt")
        if not (ozt or (ui and name.lower().endswith(".ozj"))):
            continue
        checked_bytes(assets, name, expected, verify_only=True)
        if ui:
            groups["UI"].append(assets/name)
        if ozt:
            groups["OZT"].append(assets/name)
            if ui:
                groups["UI-OZT"].append(assets/name)
    if tuple(map(len, groups.values())) != (83, 11, 75):
        raise ValueError("Unexpected V8.9.0 asset counts")
    binaries = [work/"before", work/"after"]
    for src, binary in zip((baseline, game/"client/src"), binaries):
        # A reconstructed reference contains client/src only. Use the same
        # pinned upstream stb headers for both builds.
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O3", "-I", src,
                        "-I", game/"client/src/render/Texture", HERE/"ui_decode.cpp",
                        src/CODEC, "-o", binary], check=True)
    if args.gl:
        src = game/"client/src"
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O2", "-I", src,
                        HERE/"ui_draw.cpp", src/"platform/GLFunctions.cpp",
                        "-l:libEGL.so.1", "-o", work/"draw"], check=True)
    samples = 11 if args.bench else 1
    for group, files in groups.items():
        timing = {binary: [] for binary in binaries}
        for i in range(samples):
            for binary in (binaries if i%2 == 0 else binaries[::-1]):
                raw = subprocess.check_output([binary, binary.with_suffix(".bin"),
                                               "8" if args.bench else "0", *files], text=True)
                if args.bench:
                    timing[binary].append(statistics.median(map(float, raw.splitlines())))
            if not filecmp.cmp(*(binary.with_suffix(".bin") for binary in binaries), shallow=False):
                raise ValueError(f"{group} differs from V8.9.0")
        print(f"PASS {group}: {len(files)} textures and 56 header/size cases, identical decoded bytes")
        if args.gl and group != "UI-OZT":
            subprocess.run([work/"draw", *(binary.with_suffix(".bin") for binary in binaries),
                            str(len(files))], check=True,
                           env={**os.environ, "LIBGL_ALWAYS_SOFTWARE": "1", "MESA_SHADER_CACHE_DISABLE": "true"})
        if args.bench:
            old, new = (statistics.median(timing[binary]) for binary in binaries)
            print(f"{group}: {old:.1f} -> {new:.1f} median CPU us/batch, in-memory decode only")


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("game", type=Path, help="prepared game tree including client/lib/stb")
    source = ap.add_mutually_exclusive_group()
    source.add_argument("--original", type=Path, help="prepared V8.9.0 source tree")
    source.add_argument("--release", type=Path, help="c3f370e release/ directory for shallow clones")
    ap.add_argument("--assets", type=Path, help="alternate staged client asset root")
    ap.add_argument("--gl", action="store_true", help="compare three Linux Mesa compositing passes")
    ap.add_argument("--bench", action="store_true")
    with tempfile.TemporaryDirectory() as tmp:
        run(ap.parse_args(), Path(tmp).resolve())
