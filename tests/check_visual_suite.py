#!/usr/bin/env python3
"""Run the V8.9.0 visual comparisons from a single prepared Linux source tree."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from check_rigid import ORIGINAL, ROOT

PIN = "e344014d2b9cfc0928166feb63ec445de3daec56b40a9309f30d688a477f5b5f"
HERE = Path(__file__).resolve().parent


def original(name, release):
    if release:
        return (release/name).read_bytes()
    return subprocess.check_output(["git", "show", f"{ORIGINAL}:release/{name}"], cwd=ROOT)


def verify(game, manifest):
    for name, info in manifest["changes"].items():
        if name.startswith("client/src/"):
            data = (game/name).read_bytes()
            blob = hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()
            if [len(data), blob] != info["after"]:
                raise ValueError(f"Source does not match manifest: {name}")


def restore(game, work, release):
    raw = original("manifest.json", release)
    if hashlib.sha256(raw).hexdigest() != PIN:
        raise ValueError("Expected the c3f370e release manifest")
    base = json.loads(raw)
    head = json.loads((ROOT/"release/manifest.json").read_bytes())
    if base["upstream"] != head["upstream"] or base["moves"] != head["moves"]:
        raise ValueError("Upstream or source layout changed. Prepare separate trees.")
    verify(game, head)
    tree = work/"baseline"
    shutil.copytree(game/"client/src", tree/"client/src")
    subprocess.run(["git", "init", "-q"], cwd=tree, check=True)
    # Undo only changed client units, then reapply their original patches.
    # Some files are moved but unmodified in V8.9.0 and have no old hunk.
    changed = {p for p in base["changes"].keys() | head["changes"].keys()
               if p.startswith("client/src/") and base["changes"].get(p) != head["changes"].get(p)}
    for manifest, flags in [(head, ["-R"]), (base, [])]:
        include = ["--include=" + name for name in sorted(changed) if name in manifest["changes"]]
        for name, digest in manifest["patches"].items():
            if not name.startswith("patches/client/"):
                continue
            data = original(name, release) if manifest is base else (ROOT/"release"/name).read_bytes()
            if hashlib.sha256(data).hexdigest() != digest:
                raise ValueError(f"Mismatched {name}")
            if manifest is base:
                (work/name).parent.mkdir(exist_ok=True, parents=True)
                (work/name).write_bytes(data)
            if include and any(b"+++ b/" + p.encode() + b"\n" in data for p in changed):
                subprocess.run(["git", "apply", "--whitespace=nowarn", *flags, *include, "-"],
                               cwd=tree, input=data, check=True)
    verify(tree, base)
    return tree


def run(args, work):
    before = restore(args.game, work, args.release)
    ref = work/"patches/client"

    def test(script, *options):
        print(f"Running {script}", flush=True)
        subprocess.run([sys.executable, "-B", HERE/script, *options], check=True)

    def output(name):
        return ["--out", args.out/name] if args.out else []

    test("check_rigid.py", "--reference", ref/"render.patch", *output("gear"))
    if args.textures:
        test("check_ui_codecs.py", args.game, "--original", before, "--gl")
    test("check_equipment_replay.py", args.game, "--original", before)
    test("check_fx_frames.py", before, args.game, *output("effects"))
    test("check_ring.py", before, args.game)
    test("check_terrain_frame.py", before, args.game, *output("terrain"))
    if args.floor:
        test("check_terrain_frame.py", before, args.game, "--floor", args.floor, *output("installed"))
    test("check_decals.py", before, args.game)
    test("check_scene_lights.py", before, args.game)
    test("check_terrain_blocks.py", args.game, "--reference", ref/"render.patch")
    test("check_terrain_gl.py", args.game, "--reference", ref/"rhi.patch", *output("gl"))
    test("check_shadow_gl.py", args.game, "--original", before)
    test("check_chrome_gl.py", args.game, "--original", before, "--catalog")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, help="prepared candidate Mu-Linux tree")
    parser.add_argument("--release", type=Path, help="c3f370e release/ directory for shallow clones")
    parser.add_argument("--out", type=Path, help="new directory for PPM frames and binary traces")
    parser.add_argument("--floor", type=Path, help="also replay a staged Floor1.mlt and height variants")
    parser.add_argument("--textures", action="store_true", help="also verify staged UI and OZT textures with Mesa")
    options = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        run(options, Path(tmp))
