"""Check the release verifier without downloading or publishing any game assets."""
import argparse
import hashlib
import json
from pathlib import Path
import statistics
import sys
import tempfile
import time
import tracemalloc
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import stage_client as client


def fixture(root, manifest, full=False):
    files = json.loads(client.MANIFEST.read_text("utf-8"))
    if not full:
        files = {name: files[name] for name in (client.PLAYER, client.FLOOR, "Config.ini")}
    for name, row in files.items():
        path = root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        data = bytes(row[0])
        if name == client.FLOOR:
            data = b"MLT1" + data[4:]
            row[1] = "mlt1:" + hashlib.sha256(data).hexdigest()
        else:
            row[1] = hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()
        path.write_bytes(data)
    manifest.write_text(json.dumps(files), "utf-8")
    return files


class Verify(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        work = Path(tmp.name).resolve()
        self.root = work / "export"
        self.manifest = work / "manifest.json"
        self.files = fixture(self.root, self.manifest)

    def verify(self):
        return client.verify_client(self.root, self.manifest)

    def test_content(self):
        self.assertEqual(self.verify(), self.files)
        path = self.root / "Config.ini"
        path.write_bytes(b"!" * path.stat().st_size)
        self.assertRaises(ValueError, self.verify)
        path.unlink()
        self.assertRaises(ValueError, self.verify)

    def test_floor(self):
        path = self.root / client.FLOOR
        data = bytearray(path.read_bytes())
        data[9:12] = b"rgb"
        path.write_bytes(data)
        self.assertEqual(self.verify(), self.files)
        data[7] ^= 1  # Collision flags must still be checked.
        path.write_bytes(data)
        self.assertRaises(ValueError, self.verify)

    def test_extra(self):
        (self.root / client.PLAYER).with_name(".guest").touch()
        self.assertRaises(ValueError, self.verify)

    def test_links(self):
        for path in (self.root / "Config.ini", self.root / "Content"):
            original = self.root.parent / path.name
            path.rename(original)
            try:
                path.symlink_to(original, target_is_directory=original.is_dir())
            except (OSError, NotImplementedError):
                self.skipTest("symlink creation unavailable")
            self.assertRaises(ValueError, self.verify)
            path.unlink()
            original.rename(path)


def bench():
    with tempfile.TemporaryDirectory() as tmp:
        base = Path(tmp).resolve()
        root, manifest = base / "export", base / "manifest.json"
        files = fixture(root, manifest, full=True)
        tracemalloc.start()
        client.verify_client(root, manifest)
        peak = tracemalloc.get_traced_memory()[1]
        tracemalloc.stop()
        samples = []
        for _ in range(12):
            t = time.perf_counter()
            client.verify_client(root, manifest)
            samples.append((time.perf_counter() - t) * 1000)
        print(f"{len(files)} synthetic files, median {statistics.median(samples):.3f} ms, peak {peak} B")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bench", action="store_true")
    if parser.parse_args().bench:
        bench()
    else:
        unittest.main()
