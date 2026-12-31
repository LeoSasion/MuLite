#!/usr/bin/env python3
"""Compare startup, temporary disk footprint and HTTP bodies using synthetic bundles."""
import argparse
import asyncio
import gc
import gzip
import hashlib
import importlib.util
import json
from pathlib import Path
import random
import statistics
import subprocess
import tempfile
import time

from aiohttp import web
from aiohttp.test_utils import TestServer, TestClient

ROOT = Path(__file__).resolve().parents[1]
BASE = "5016c6fa5a3c07e3f207543f679e9659e766144f"
GATEWAY = "tools/serve_web.py"
PATCH = "release/patches/client/platform.patch"


def load(path):
    spec = importlib.util.spec_from_file_location("gateway", path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod.create_app


def source(patch, name):
    header = f"+++ b/client/src/platform/Web/{name}\n".encode()
    block = patch.split(header)[1].split(b"diff --git ")[0].split(b"\n", 1)[1]
    return b"".join(line.removeprefix(b"+") for line in block.splitlines(keepends=True))


async def verify(app, files):
    async with TestClient(TestServer(app), auto_decompress=False) as client:
        for name, content in files.items():
            path = "/" if name == "index.html" else "/" + name
            headers = {"Accept-Encoding": "br,gzip"}
            cold = await client.get(path, headers=headers)
            data = await cold.read()
            enc = cold.headers.get("Content-Encoding")
            assert cold.status == 200 and (gzip.decompress(data) if enc else data) == content
            headers["If-None-Match"] = cold.headers["ETag"]
            hot = await client.get(path, headers=headers)
            assert hot.status == 304 and await hot.read() == b""
            print(f"{path:16s} {enc or 'identity':8s} {len(data)} B, revalidation 304/0 B")


async def run(reference):
    def original(path):
        if reference:
            return (reference / path).read_bytes()
        return subprocess.check_output(["git", "show", BASE + ":" + path], cwd=ROOT)

    before = original(GATEWAY)
    if hashlib.sha256(before).hexdigest() != "5eb23e07e47feec825af1c9403b747a4c6ba0c53df71d2611ebdc7f043b2c7bc":
        raise ValueError("Expected the original 5016c6f gateway")
    patches = [original(PATCH), (ROOT / PATCH).read_bytes()]
    manifest = json.loads((ROOT / "release/client.json").read_bytes())
    rng = random.Random(917)

    def blob(n):
        length = n * 70 // 100
        return rng.randbytes(length) + bytes(n - length)

    files = {"main.data": blob(sum(row[0] for row in manifest.values())),
             "main.js": blob(163840), "main.wasm": blob(3200000)}
    samples = [[], []]
    with tempfile.TemporaryDirectory() as scratch:
        site = Path(scratch).resolve()
        old = site / "original.py"
        old.write_bytes(before)
        factories = [load(old), load(ROOT / GATEWAY)]
        stage = site / "stage"
        stage.mkdir()
        for name, content in files.items():
            (site / name).write_bytes(content)
        prev, tempfile.tempdir = tempfile.tempdir, str(stage)
        try:
            for r in range(-3, 21):  # one HTTP check and two warm-ups
                for i in ([0, 1] if r % 2 == 0 else [1, 0]):
                    for name in ("index.html", "browser.js"):
                        files[name] = source(patches[i], name)
                        (site / name).write_bytes(files[name])
                    app = factories[i](site, "http://localhost", "127.0.0.1", 55901)
                    if r == -3:
                        print("HTTP", ["original", "current"][i])
                        await verify(app, files)
                        continue
                    gc.collect()
                    runner = web.AppRunner(app)
                    start = time.perf_counter_ns()
                    cpu = time.process_time_ns()
                    await runner.setup()
                    wall_ms = (time.perf_counter_ns() - start) / 1e6
                    cpu_ms = (time.process_time_ns() - cpu) / 1e6
                    size = sum(p.stat().st_size for p in stage.rglob("*") if p.is_file())
                    await runner.cleanup()
                    assert not any(stage.iterdir())
                    if r >= 0:
                        samples[i].append((wall_ms, cpu_ms, size))
        finally:
            tempfile.tempdir = prev
    for label, rows in zip(("original", "current"), samples):
        for key, values in zip(("wall_ms", "cpu_ms", "temporary_bytes"), zip(*rows)):
            print(label, key, "P50", statistics.median(values), "P95", sorted(values)[19])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--reference", type=Path, help="original checkout for shallow repositories")
    asyncio.run(run(parser.parse_args().reference))
