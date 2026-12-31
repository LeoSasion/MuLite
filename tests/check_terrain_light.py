#!/usr/bin/env python3
"""Exercise the shipping LT1 light functions against the original V8.9.0 patch."""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PATCH = "release/patches/client/game/terrain.patch"
ORIGINAL = "c3f370e2f381541606556aee2f9527eb73bbdb82"
DIGEST = "d993181f60f684434226fc2e725ee440444b15bac5e9ef3052bff2591ce8698e"


def extract(patch, path):
    # Both functions must be present together at the top of the first hunk.
    unit = b"client/src/game/terrain/Terrain_Light.cpp"
    block = patch.split(b"diff --git a/" + unit + b" b/" + unit + b"\n")[1]
    first = block.split(b"@@ -1,", 1)[1].split(b"\n@@ ", 1)[0]
    code = b"".join(line[1:] for line in first.splitlines(keepends=True)[1:]
                    if line.startswith((b" ", b"+")))
    start = code.index(b"void __cdecl RequestTerrainLight(")
    end = code.index(b"\n}", code.index(b"void __cdecl AddTerrainLight(", start)) + 2
    path.write_bytes(code[start:end] + b"\n")


def extract_frame(path):
    patch = (ROOT / "release/patches/client/render.patch").read_bytes()
    unit = b"client/src/render/terrain/TerrainFrame.cpp"
    block = patch.split(b"diff --git a/" + unit + b" b/" + unit + b"\n")[1].split(b"diff --git ")[0]
    expected = block.splitlines()[0].split(b"..")[1].split()[0]
    code = b"".join(line[1:] for line in block.splitlines(keepends=True)[4:]
                    if line.startswith((b" ", b"+")))
    if subprocess.check_output(["git", "hash-object", "--stdin"], input=code).strip() != expected:
        raise ValueError("expected a complete TerrainFrame.cpp hunk")
    # Count actual bytes while retaining the production copy operation.
    code = code[code.index(b"namespace TerrainDraw {"):]
    path.write_bytes(code.replace(b"std::memcpy(", b"CopyLight("))


def run(work, args):
    reference = (args.reference.read_bytes() if args.reference else
                 subprocess.check_output(["git", "show", ORIGINAL + ":" + PATCH], cwd=ROOT))
    if hashlib.sha256(reference).hexdigest() != DIGEST:
        raise ValueError("expected original c3f370e terrain.patch")
    extract_frame(work / "frame.inc")
    extract(reference, work / "baseline.inc")
    extract((ROOT / PATCH).read_bytes(), work / "current.inc")
    subprocess.run(["git", "init", "-q"], cwd=work, check=True)
    headers = ["--include=client/src/game/terrain/" + h + ".h" for h in ("TowerGrid", "LiteMaps", "Tower")]
    subprocess.run(["git", "apply", *headers, ROOT / PATCH], cwd=work, check=True)
    flags = ["-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"] if args.sanitize else ["-O3"]
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++17", *flags, "-Iclient/src", "-I.",
                    ROOT / "tests/terrain_light.cpp", "-o", "lights"], cwd=work, check=True)
    subprocess.run(["./lights"] + (["--bench"] if args.bench else []), cwd=work, check=True)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--reference", type=Path, help="V8.9.0 terrain.patch for shallow clones")
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument("--bench", action="store_true")
    mode.add_argument("--sanitize", action="store_true")
    with tempfile.TemporaryDirectory() as tmp:
        run(Path(tmp), ap.parse_args())
