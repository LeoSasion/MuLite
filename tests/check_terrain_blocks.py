#!/usr/bin/env python3
"""Check block culling against V8.9.0 with the real terrain frustum and tile picker."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PATCH = "release/patches/client/render.patch"
ORIGINAL = "c3f370e2f381541606556aee2f9527eb73bbdb82"
DIGEST = "5d5ff18f59d9cac5e947cf4b279cda4a776d58a5a201e25be7b45aa431a5072a"
UNIT = Path("client/src/render/terrain/Terrain_RenderBlocks.cpp")


def run(work, args):
    source = args.game.resolve()
    reference = (args.reference.read_bytes() if args.reference else
                 subprocess.check_output(["git", "show", ORIGINAL + ":" + PATCH], cwd=ROOT))
    if hashlib.sha256(reference).hexdigest() != DIGEST:
        raise ValueError("expected V8.9.0 render.patch")
    subprocess.run(["git", "init", "-q"], cwd=work, check=True)
    (work / UNIT).parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source / UNIT, work / UNIT)
    for flags, patch in [(["-R"], (ROOT / PATCH).read_bytes()), ([], reference)]:
        subprocess.run(["git", "apply", *flags, "--include=" + UNIT.as_posix(), "-"],
                       cwd=work, input=patch, check=True)
    src = source / "client/src"
    cxx = [os.environ.get("CXX", "c++"), "-std=c++17", "-fno-strict-aliasing",
           "-ffunction-sections", "-fdata-sections", "-I", src]
    cxx += ["-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"] if args.sanitize else ["-O3"]
    count = ["-DTestFrustrum2D=CountVisible", "-DRenderTerrainTile=CountTile"]
    before = ["-DRenderTerrainBlock=BeforeBlock", "-DRenderTerrainFrustrum=BeforeFrustum"]
    for tree, flags, out in [(work, before, "old.o"), (source, [], "current.o")]:
        subprocess.run([*cxx, *count, *flags, "-c", tree / UNIT, "-o", out], cwd=work, check=True)
    subprocess.run([*cxx, ROOT / "tests/terrain_blocks.cpp", "old.o", "current.o",
                    src / "platform/input/Mouse_Hover.cpp", src / "game/terrain/Terrain_Utils.cpp",
                    "-Wl,--gc-sections", "-o", "blocks"], cwd=work, check=True)
    subprocess.run(["./blocks"], cwd=work, check=True)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("game", type=Path, help="prepared Mu-Linux tree")
    ap.add_argument("--reference", type=Path, help="V8.9.0 render.patch for shallow clones")
    ap.add_argument("--sanitize", action="store_true")
    with tempfile.TemporaryDirectory() as temp:
        run(Path(temp), ap.parse_args())
