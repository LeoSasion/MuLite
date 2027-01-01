"""Compare two installed WorldEffects implementations against the same LT1 inputs."""
import argparse
import os
from pathlib import Path
import statistics
import subprocess
import tempfile
import time

HERE = Path(__file__).resolve().parent
UNIT = "client/src/render/world/WorldEffects.cpp"
SHARED = ["render/entity/Entity_Render_3D.cpp", "render/entity/EquipmentVisuals.cpp",
          "render/material/MaterialVisuals.cpp", "game/frame/RenderInterpolationMath.cpp"]


def build(args, work):
    src = args.game.resolve()/"client/src"
    compiler = os.environ.get("EMXX", "em++") if args.wasm else os.environ.get("CXX", "c++")
    cxx = [compiler, "-std=c++17", "-UNDEBUG", "-ffp-contract=off", "-fno-strict-aliasing",
           "-ffunction-sections", "-fdata-sections", "-I", src]
    cxx += (["-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"]
            if args.sanitize else ["-O2"])
    link = ["-Wl,--gc-sections"]
    if args.wasm:
        cxx += ["-msimd128", "-msse2", "-fsigned-char", "-DMU_RENDER_WEBGPU"]
        link += ["-sNODERAWFS=1", "-sENVIRONMENT=node", "-sEXIT_RUNTIME=1", "-sALLOW_MEMORY_GROWTH=1"]
    # Use identical emitters, RNG, model context, registry and math on both sides.
    shared = []
    for source in [HERE/"world_effects.cpp", *(src/name for name in SHARED)]:
        obj = work/(source.stem+".o")
        subprocess.run([*cxx, "-c", source, "-o", obj], check=True)
        shared.append(obj)
    suffix = ".js" if args.wasm else ""
    binaries = [work/(label+suffix) for label in ("before", "after")]
    for tree, binary in zip([args.before, args.game], binaries):
        subprocess.run([*cxx, tree.resolve()/UNIT, *shared, *link, "-o", binary], check=True)
    return binaries


def run(args, work):
    floor = args.game.resolve()/"client/bin/Client/Content/map/04-LostTower/terrain/Floor1.mlt"
    binaries = build(args, work)
    runner = [os.environ.get("NODE", "node")] if args.wasm else []
    a, b = [subprocess.check_output([*runner, exe, floor]) for exe in binaries]
    if not a or a != b:
        raise RuntimeError("Sprite, owner, work count or RNG mismatch")
    print(f"PASS 921 LT1 props and 54 steps, {len(a)} identical trace bytes")
    samples = {}
    for pair in range(args.pairs):
        if pair and args.pause:
            time.sleep(args.pause)
        results = {}
        for exe in (binaries if pair % 2 == 0 else binaries[::-1]):
            rows = subprocess.check_output([exe, floor, "bench"], text=True)
            results[exe] = [row.split(",") for row in rows.splitlines()]
            if len(results[exe]) != 4:
                raise ValueError("Missing benchmark case")
        for x, y in zip(*(results[exe] for exe in binaries)):
            if x[:4] != y[:4]:
                raise ValueError(f"Different sprite counts {x} vs {y}")
            times = tuple(sum(map(float, row[6:])) for row in (x, y))
            samples.setdefault((*x[:4], *x[4:6], *y[4:6]), []).append(times)
    for (mode, n, passes, draws, old, old_b, new, new_b), times in samples.items():
        a, b = map(statistics.median, zip(*times))
        print(f"mode {mode} pool {n}, {passes} passes, {draws} sprites, allocations {old} -> {new}, "
              f"requested bytes {old_b} -> {new_b}, median CPU us {a:.3f} -> {b:.3f}, "
              f"faster {sum(v<u for u,v in times)}/{len(times)}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path, help="reference game tree for WorldEffects.cpp only")
    parser.add_argument("game", type=Path, help="prepared current game tree including client assets")
    parser.add_argument("--pause", type=float, default=0, help="sleep seconds between measurement pairs")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--pairs", type=int, default=0, help="alternate order of warmed CPU comparisons")
    mode.add_argument("--sanitize", action="store_true")
    mode.add_argument("--wasm", action="store_true", help="compare both Emscripten builds under Node")
    args = parser.parse_args()
    if args.pairs < 0 or args.pause < 0:
        parser.error("nonnegative pairs and pause required")
    with tempfile.TemporaryDirectory() as tmp:
        run(args, Path(tmp).resolve())
