#!/usr/bin/env python3
"""Compare rigid gear to the original V8.9.0 release, never to the previous step."""
import argparse
import hashlib
import os
from pathlib import Path
from statistics import median
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PATCH = "release/patches/client/render.patch"
ORIGINAL = "c3f370e2f381541606556aee2f9527eb73bbdb82"
DIGEST = "5d5ff18f59d9cac5e947cf4b279cda4a776d58a5a201e25be7b45aa431a5072a"


def build(dest, patch):
    dest.mkdir()
    subprocess.run(["git", "init", "-q"], cwd=dest, check=True)
    subprocess.run(["git", "apply", "--include=client/src/render/entity/Paladin*",
                    "--whitespace=nowarn", "-"], cwd=dest, input=patch, check=True)
    src = dest / "client/src"
    code = (src / "render/entity/PaladinVisuals.cpp").read_text()
    section = code[code.index("void DrawRigid("):code.index("void DrawLance(")]
    # Use the real socket call sites too. Their signatures can differ between revisions.
    for gear in ("Shield", "Lance"):
        start = code.index("DrawRigid(Paladin" + gear + "::")
        call = code[start:code.index(";", start)+1]
        section += f"void draw{gear}(const float transform[3][4], const Light& lighting) {{ {call} }}\n"
    (dest / "DrawRigid.inc").write_text(section)
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", "-O3", "-ffp-contract=off",
                    "-I", src, "-I", dest, ROOT / "tests/rigid_frames.cpp", "-o", "probe"],
                   cwd=dest, check=True)
    subprocess.run(["./probe"], cwd=dest, check=True)


def compare(ref, current):
    magic, size, peak, a = ref.split(b"\n", 3)
    magic2, size2, peak2, b = current.split(b"\n", 3)
    w, h = map(int, size.split())
    if ((magic, size, peak) != (magic2, size2, peak2) or magic != b"P6" or peak != b"255"
            or len(a) != w*h*3 or len(b) != len(a)):
        raise ValueError("invalid or mismatched frames")
    black = b"\0\0\0"
    union = changed = 0
    for i in range(0, len(a), 3):
        x, y = a[i:i+3], b[i:i+3]
        union += x != black or y != black
        changed += x != y
    if not union:
        raise ValueError("empty frame")
    return changed, union


def run(original, out, bench):
    if hashlib.sha256(original).hexdigest() != DIGEST:
        raise ValueError("reference must be the original c3f370e render.patch")
    before, after = out / "original", out / "current"
    build(before, original)
    build(after, (ROOT / PATCH).read_bytes())
    frames = sorted(p.name for p in before.glob("*.ppm"))
    if len(frames) != 8 or frames != sorted(p.name for p in after.glob("*.ppm")):
        raise ValueError("missing frames")
    failed = []
    for name in frames:
        n, total = compare((before/name).read_bytes(), (after/name).read_bytes())
        print(f"{name:18} {n:6}/{total}  {100*n/total:.5f}%")
        if n*10 >= total:
            failed.append(name)
    if failed:
        raise SystemExit("Difference >=10%: " + ", ".join(failed))
    if bench:
        times = {before: [], after: []}
        for i in range(11):
            for path in ([before, after] if i % 2 == 0 else [after, before]):
                result = subprocess.check_output(["./probe", "bench"], cwd=path)
                times[path].append(float(result.split()[0]))
        for path, samples in times.items():
            print(f"{path.name}: {median(samples):.3f} CPU us/pair (median), {samples}")


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--reference", type=Path, help="original render.patch for shallow clones")
    ap.add_argument("--out", type=Path, help="new directory to retain captures")
    ap.add_argument("--bench", action="store_true")
    args = ap.parse_args()
    original = (args.reference.read_bytes() if args.reference else
                subprocess.check_output(["git", "show", ORIGINAL + ":" + PATCH], cwd=ROOT))
    if args.out:
        args.out.mkdir(parents=True)
        run(original, args.out.resolve(), args.bench)
    else:
        with tempfile.TemporaryDirectory() as temp:
            run(original, Path(temp), args.bench)
