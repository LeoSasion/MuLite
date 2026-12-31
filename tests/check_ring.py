#!/usr/bin/env python3
"""Compare the submitted ring vertices, color, UV and batching with V8.9.0."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
UNIT = Path("render/effects/Effect_Tick.cpp")
DIGEST = "c44c9a910d57ee5f0e873a9fc30e6d6f87d21e98abd6f841d3b3846ab55a21ad"


def run(work, args):
    original = (args.original.resolve() / "client/src" / UNIT).read_bytes()
    if hashlib.sha256(original).hexdigest() != DIGEST:
        raise ValueError("expected Effect_Tick.cpp from V8.9.0")
    start = original.index(b"void __cdecl\nEffect_DrawRing(")
    end = original.index(b"\n}", start) + 2
    # Link the old function as a separate unit with the same projection math.
    (work / "before.cpp").write_bytes(b'#include "stdafx.h"\n#include "render/BufferedDraw.h"\n'
                                      + original[start:end].replace(b"Effect_DrawRing(", b"BeforeRing("))
    src = args.current.resolve() / "client/src"
    flags = (["-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"]
             if args.sanitize else ["-O3"])
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", *flags, "-fno-strict-aliasing",
                    "-ffp-contract=off", "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections",
                    "-I", src, HERE / "ring.cpp", "before.cpp", src / UNIT, src / "render/BufferedDraw.cpp",
                    src / "render/Render_LegacyTransforms.cpp", src / "game/math/Math_3D.cpp",
                    src / "render/effects/EffectMotion.cpp",
                    "-o", "ring"], cwd=work, check=True)
    subprocess.run(["./ring"] + (["--bench"] if args.bench else []), cwd=work, check=True)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("original", type=Path, help="prepared V8.9.0 tree")
    ap.add_argument("current", type=Path, help="prepared candidate tree")
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument("--bench", action="store_true")
    mode.add_argument("--sanitize", action="store_true")
    with tempfile.TemporaryDirectory() as tmp:
        run(Path(tmp), ap.parse_args())
