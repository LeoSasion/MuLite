#!/usr/bin/env python3
"""Compare actual terrain shaders and light uploads on Linux with surfaceless Mesa EGL."""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PATCH = "release/patches/client/rhi.patch"
ORIGINAL = "c3f370e2f381541606556aee2f9527eb73bbdb82"
DIGEST = "b3d36522211e7f3a227b0cbcb76278bf8158a2201786661cf48ff9e87dae8608"
UNIT = Path("client/src/rhi/GL/TerrainRenderer.cpp")


def run(work, args):
    source = args.game.resolve()
    reference = (args.reference.read_bytes() if args.reference else
                 subprocess.check_output(["git", "show", ORIGINAL + ":" + PATCH], cwd=ROOT))
    if hashlib.sha256(reference).hexdigest() != DIGEST:
        raise ValueError("expected the V8.9.0 rhi.patch")
    # Restore just the renderer, in a temporary directory. The two builds
    # share the same real GL loader, matrices and generated test textures.
    subprocess.run(["git", "init", "-q"], cwd=work, check=True)
    (work / UNIT).parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(source / UNIT, work / UNIT)
    for flags, patch in [(["-R"], (ROOT / PATCH).read_bytes()), ([], reference)]:
        subprocess.run(["git", "apply", *flags, "--include=" + UNIT.as_posix(), "-"],
                       cwd=work, input=patch, check=True)
    src = source / "client/src"
    cxx = [os.environ.get("CXX", "c++"), "-std=c++17", "-O2", "-I", src]
    subprocess.run([*cxx, "-DTerrainRendererGL=BaselineGL", "-c", work / UNIT, "-o", "old.o"],
                   cwd=work, check=True)
    subprocess.run([*cxx, ROOT / "tests/terrain_gl.cpp", source / UNIT, "old.o",
                    src / "platform/GLFunctions.cpp", src / "render/RenderState.cpp",
                    "-l:libEGL.so.1", "-o", "terrain"], cwd=work, check=True)
    if args.out:
        (args.out/"original").mkdir(parents=True)
        (args.out/"current").mkdir()
    subprocess.run([work/"terrain", *(["--save"] if args.out else [])], cwd=args.out or work, check=True,
                   env={**os.environ, "LIBGL_ALWAYS_SOFTWARE": "1", "MESA_SHADER_CACHE_DISABLE": "true"})


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("game", type=Path, help="prepared Mu-Linux tree")
    ap.add_argument("--reference", type=Path, help="V8.9.0 rhi.patch for shallow clones")
    ap.add_argument("--out", type=Path, help="new directory for the 20 pairs of Mesa captures")
    with tempfile.TemporaryDirectory() as temp:
        run(Path(temp), ap.parse_args())
