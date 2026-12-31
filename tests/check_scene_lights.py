#!/usr/bin/env python3
"""Replay V8.9.0 and current Gfx light selection with a fixed Linux or wasm32 clock."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
UNIT = Path("render/Gfx.cpp")
PIN = "45a78dbe2c9f6a77255e820fd486fb0d1f9a2de2b7973e749b31e38f1b9335f7"


def run(work, args):
    original = args.original.resolve() / "client/src" / UNIT
    current = args.current.resolve() / "client/src"
    if hashlib.sha256(original.read_bytes()).hexdigest() != PIN:
        raise ValueError("Expected Gfx.cpp from V8.9.0")
    # Keep both pools and their static clocks independent. Both copies use
    # the same public API and send real 517-float packets to the test device.
    header = (current / UNIT.with_suffix(".h")).read_bytes()
    (work / "BeforeGfx.h").write_bytes(header.replace(b"namespace Gfx {", b"namespace BeforeGfx {", 1))
    flags = (["-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"]
             if args.sanitize else ["-O3"])
    compiler = os.environ.get("CXX", "c++")
    clock = "_ZNSt6chrono3_V212steady_clock3nowEv"  # libstdc++
    output = "lights"
    link = []
    if args.wasm:
        compiler = os.environ.get("EMXX", "em++")
        clock = "_ZNSt3__26chrono12steady_clock3nowEv"  # Emscripten libc++
        flags += ["-msimd128", "-msse2", "-pthread", "-fsigned-char", "-fno-strict-aliasing"]
        link = ["-sENVIRONMENT=node", "-sEXIT_RUNTIME=1"]
        output = "lights.js"
    cxx = [compiler, "-std=c++17", *flags, "-UNDEBUG", "-ffp-contract=off", f'-DCLOCK_SYMBOL="{clock}"',
           "-DMU_RENDER_WEBGPU", "-ffunction-sections", "-fdata-sections", "-I", current, "-I", work]
    subprocess.run([*cxx, "-DGfx=BeforeGfx", "-DRenderState=BeforeRenderState", "-c", original,
                    "-o", "before.o"], cwd=work, check=True)
    subprocess.run([*cxx, "before.o", current / UNIT, HERE / "scene_lights.cpp",
                    *link, "-Wl,--gc-sections", f"-Wl,--wrap={clock}", "-o", output], cwd=work, check=True)
    runner = [os.environ.get("NODE", "node")] if args.wasm else []
    subprocess.run([*runner, "./" + output] + (["--bench"] if args.bench else []), cwd=work, check=True)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("original", type=Path, help="prepared c3f370e tree")
    ap.add_argument("current", type=Path, help="prepared candidate tree")
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument("--bench", action="store_true")
    mode.add_argument("--sanitize", action="store_true")
    mode.add_argument("--wasm", action="store_true", help="compare wasm32 SIMD under Node")
    with tempfile.TemporaryDirectory() as tmp:
        run(Path(tmp), ap.parse_args())
