#!/usr/bin/env python3
"""Compare two prepared MuLite trees at the FX interpolation, restoration and submission boundary."""
import argparse
import hashlib
import os
from pathlib import Path
import statistics
import subprocess
import tempfile
from check_rigid import compare

HERE = Path(__file__).resolve().parent
# SHA-256 of the V8.9.0 (c3f370e) sources. Includes unchanged upstream code.
BASE = {
    "game/frame/FramePointerSet.h": "d27e79c7c3b81f6b0837e4dcf2e7ffcac80eb6c9788fa80a9ce2230221ebf97d",
    "game/frame/RenderDerivedState.cpp": "54341020c0b83f6a3bdc286516a2780cfd7d73782382115057994bf1ae952a61",
    "render/entity/PaladinVisuals.cpp": "9c1db50a431cc25db9054efd4557d459f9ffa46d88641aaa0dc4583ee54403d3",
    "game/frame/RenderFxSnapshots.h": "585704ec7ba017fe9b6a3add9e15fa253f1a331f7e18f3898c3f43aff6d4b083",
    "game/frame/RenderFxSnapshots.cpp": "223500dd820cfc6881ddaf1c58fd96b4fcd72a5a7037e4d174fba8a5d0f41313",
    "game/frame/RenderInterpolation.cpp": "ad5f75dc53c2c23f894c58f40872efe90bf4c2faf75eb5f1a6aa348e8e3e084d",
    "game/frame/RenderInterpolationMath.cpp": "e6ed933825774cba891f8073e65109889ebd4f72d5d2986a8e8ea7bb157b6459",
    "game/frame/RenderSnapshots.cpp": "caee65e89ceab3578d7962ae42502e8d13da28ee55870dcd894d550cc1786dc4",
    "render/BufferedDraw.cpp": "8f565ce776c33810dd9effb95da2b1ddd8b01b384a136695902e1d66966f76a0",
    "render/effects/Joint_Render.cpp": "8f00c62a40139dcea7bf63e4cc4ce1d32353f657d60173604cf7c2576d698974",
}


def render(game, out, original):
    src = game.resolve() / "client/src"
    if original:
        for name, digest in BASE.items():
            if hashlib.sha256((src/name).read_bytes()).hexdigest() != digest:
                raise ValueError(f"{name} differs from original c3f370e")
    out.mkdir()
    included = {"RenderInterpolation.cpp", "PaladinVisuals.cpp"}
    units = [src/p for p in BASE if p.endswith(".cpp") and Path(p).name not in included]
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O3", "-ffp-contract=off",
                    "-fno-strict-aliasing", "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections",
                    "-I", src, HERE / "fx_frames.cpp", *units, "-o", "fx"], cwd=out, check=True)
    subprocess.run(["./fx"], cwd=out, check=True)


def verify(before, after):
    for n in range(52):
        name = f"frame{n:03}.ppm"
        changed, total = compare((before/name).read_bytes(), (after/name).read_bytes())
        print(f"{name}   {changed}/{total}   {changed/total:.5%}")
        if changed*10 >= total:
            raise SystemExit(f"{name} changed by at least 10%")
    reference = (before/"fx.trace").read_bytes()
    if not reference or reference != (after/"fx.trace").read_bytes():
        raise SystemExit("Snapshot, draw state or vertex stream mismatch")
    print(f"Matched {len(reference)} trace bytes including FX payloads and draw order")


def bench(a, b):
    times = {a: {}, b: {}}
    for i in range(11):
        for side in ([a,b] if i%2 == 0 else [b,a]):
            raw = subprocess.check_output(["./fx", "bench"], cwd=side, text=True)
            for line in raw.splitlines():
                key, value = line.split()
                times[side].setdefault(key, []).append(float(value))
    for key in times[a]:
        av, bv = (statistics.median(times[s][key]) for s in (a,b))
        print(f"{key:12} {av:9.3f} -> {bv:9.3f} CPU us")


def run(args, out):
    a, b = out/"original", out/"current"
    render(args.original, a, True)
    render(args.current, b, False)
    verify(a, b)
    if args.bench:
        bench(a, b)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("original", type=Path, help="prepared V8.9.0 directory")
    parser.add_argument("current", type=Path, help="prepared candidate directory")
    parser.add_argument("--out", type=Path, help="new directory to retain frames and traces")
    parser.add_argument("--bench", action="store_true")
    args = parser.parse_args()
    if args.out:
        args.out.mkdir(parents=True)
        run(args, args.out.resolve())
    else:
        with tempfile.TemporaryDirectory() as work:
            run(args, Path(work))
