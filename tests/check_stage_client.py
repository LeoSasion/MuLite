"""Check the release verifier without downloading or publishing any game assets."""
import argparse
from contextlib import redirect_stdout
import hashlib
import io
import json
from pathlib import Path
import shutil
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


def receipt(root, files):
    path = root.parent.parent / "tools/mulite-v7-player.json"
    path.parent.mkdir()
    path.write_text(json.dumps({"player": files[client.PLAYER]}), "utf-8")


class Verify(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        work = Path(tmp.name).resolve()
        self.root = work / "client/bin/Client"
        self.output = work / "new/export"
        self.manifest = work / "manifest.json"
        self.files = fixture(self.root, self.manifest)
        receipt(self.root, self.files)

    def export(self):
        with redirect_stdout(io.StringIO()):
            client.stage(self.root, self.output, self.manifest)

    def verify(self):
        return client.verify_client(self.root, self.manifest)

    def test_content(self):
        self.assertEqual(self.verify(), self.files)
        path = self.root / "Config.ini"
        path.write_bytes(b"!" * path.stat().st_size)
        self.assertRaises(ValueError, self.verify)
        path.unlink()
        self.assertRaises(ValueError, self.verify)

    def test_large_blob(self):
        path = self.root / client.PLAYER
        with path.open("r+b") as out:
            out.seek(-1, 2)
            out.write(b"!")
        self.assertRaises(ValueError, self.verify)
        self.assertRaises(ValueError, self.export)
        self.assertFalse(self.output.parent.exists())

    def test_export(self):
        self.export()
        self.assertEqual(client.verify_client(self.output, self.manifest), self.files)
        self.assertRaises(ValueError, self.export)
        for name in self.files:
            self.assertEqual((self.output / name).read_bytes(), (self.root / name).read_bytes())

    def test_export_rollback(self):
        # Config.ini is last. Only directories created by this run can be removed.
        (self.root / "Config.ini").unlink()
        self.assertRaises(ValueError, self.export)
        self.assertFalse(self.output.parent.exists())
        self.output.mkdir(parents=True)
        self.assertRaises(ValueError, self.export)
        self.assertEqual(list(self.output.iterdir()), [])

    def test_output_link(self):
        other = self.output.parent.with_name("other")
        other.mkdir()
        try:
            self.output.parent.symlink_to(other, target_is_directory=True)
        except (OSError, NotImplementedError):
            self.skipTest("symlink creation unavailable")
        self.assertRaises(ValueError, self.export)
        self.assertEqual(list(other.iterdir()), [])

    def test_bad_manifest_paths(self):
        for name in ("../Config.ini", "/Config.ini", "config.ini", "Content//Config.ini"):
            self.manifest.write_text(json.dumps({**self.files, name: self.files["Config.ini"]}), "utf-8")
            self.assertRaises(ValueError, self.export)
            self.assertFalse(self.output.parent.exists())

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
            self.assertRaises(ValueError, self.export)
            path.unlink()
            original.rename(path)


def bench():
    with tempfile.TemporaryDirectory() as tmp:
        base = Path(tmp).resolve()
        root, manifest = base / "client/bin/Client", base / "manifest.json"
        files = fixture(root, manifest, full=True)
        receipt(root, files)
        tracemalloc.start()
        client.verify_client(root, manifest)
        peak = tracemalloc.get_traced_memory()[1]
        tracemalloc.stop()
        samples = []
        for _ in range(12):
            t = time.perf_counter()
            client.verify_client(root, manifest)
            samples.append((time.perf_counter() - t) * 1000)
        print(f"{len(files)} synthetic files, verify median {statistics.median(samples):.3f} ms, peak {peak} B")
        output = base / "export"
        samples = []
        for _ in range(12):
            with redirect_stdout(io.StringIO()):
                t = time.perf_counter()
                client.stage(root, output, manifest)
                samples.append((time.perf_counter() - t) * 1000)
            if client.verify_client(output, manifest) != files:
                raise ValueError("Export mismatch")
            shutil.rmtree(output)
        print(f"export median {statistics.median(samples):.3f} ms")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bench", action="store_true")
    if parser.parse_args().bench:
        bench()
    else:
        unittest.main()
