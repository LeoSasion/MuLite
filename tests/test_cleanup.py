"""Exercise file cleanup and export on small, isolated worktrees."""
from contextlib import chdir
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import call, patch

from tools.stage_client import stage

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("install73", ROOT / "MuLite-V7.3/install.py")
installer = importlib.util.module_from_spec(spec)
spec.loader.exec_module(installer)


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)
    return [len(data), installer.digest(path)]


class CleanupTest(unittest.TestCase):
    def setUp(self):
        work = self.enterContext(tempfile.TemporaryDirectory())
        self.enterContext(chdir(work))
        self.retired = Path("server/MuServer/Data/Maps/00-Lorencia/Map.toml")
        self.src = "Content/map/00-Lorencia/texture.OZJ"
        self.dst = "Content/item/texture.OZJ"
        self.meta = {
            "changes": {},
            "retired": {str(self.retired): write(self.retired, b"old map")},
            "terrain": {},
            "assets": {self.src: write(installer.ROOT / self.src, b"texture")},
            "move": {self.src: self.dst},
        }

    def test_local_edit_stops_preflight(self):
        self.retired.write_bytes(b"my edit")
        with patch.object(installer, "patch") as apply_patch:
            with self.assertRaisesRegex(ValueError, "Map.toml"):
                installer.preflight(self.meta, {})
            apply_patch.assert_not_called()
        self.assertEqual(self.retired.read_bytes(), b"my edit")
        self.assertTrue((installer.ROOT / self.src).is_file())

    def test_rollback_restores_moved_and_retired_files(self):
        with patch.object(installer, "patch") as apply_patch, \
                patch.object(installer, "verify", side_effect=ValueError("abort")):
            with self.assertRaisesRegex(ValueError, "abort"):
                installer.apply(self.meta, {})
            self.assertEqual(apply_patch.call_args_list, [call(), call("--reverse")])
        self.assertEqual(self.retired.read_bytes(), b"old map")
        self.assertEqual((installer.ROOT / self.src).read_bytes(), b"texture")
        self.assertFalse((installer.ROOT / self.dst).parent.exists())
        self.assertFalse(list(Path.cwd().glob(".mulite73-*")))

    def test_unlisted_files_survive(self):
        local = self.retired.with_name("map.local.toml")
        local.write_bytes(b"local settings")
        with patch.object(installer, "patch"), patch.object(installer, "verify"):
            installer.apply(self.meta, {})
        self.assertFalse(self.retired.exists())
        self.assertEqual(local.read_bytes(), b"local settings")
        self.assertEqual((installer.ROOT / self.dst).read_bytes(), b"texture")
        self.assertFalse(list(Path.cwd().glob(".mulite73-*")))

    def test_stage_excludes_credentials_and_protects_existing_output(self):
        player = "Content/player/base/player.bmd"
        row = write(installer.ROOT / player, b"model")
        write(installer.RECEIPT, json.dumps({"player": row}).encode())
        write(installer.ROOT / "User/guest-123.bin", bytes(16))
        manifest = Path("client.json")
        manifest.write_text(json.dumps({player: row}), encoding="utf8")
        output = Path("export")
        stage(installer.ROOT, output, manifest)
        self.assertEqual([p for p in output.rglob("*") if p.is_file()], [output / player])
        with self.assertRaises(ValueError):
            stage(installer.ROOT, output, manifest)
        self.assertEqual((output / player).read_bytes(), b"model")
