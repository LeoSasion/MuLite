"""Validate the tower and guest patch without a game install or external assets."""
import hashlib
import json
from pathlib import Path
import re
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
V72 = ROOT / "MuLite-V7.2"
V73 = ROOT / "MuLite-V7.3"


def read(path):
    return json.loads(path.read_text("utf8"))


class GuestsTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.meta = read(V73 / "upgrade.json")
        cls.files = read(V73 / "client.json")

    def test_patch(self):
        raw = (V73 / "update.patch").read_bytes()
        self.assertEqual(self.meta["patch"], hashlib.sha1(b"blob %d\0" % len(raw) + raw).hexdigest())
        stats = subprocess.check_output(["git", "apply", "--numstat", "-z", V73 / "update.patch"], cwd=ROOT)
        names = [r.split(b"\t", 2)[2].decode() for r in stats.split(b"\0") if r]
        hashes = re.findall(rb"^index ([0-9a-f]{40})\.\.([0-9a-f]{40})", raw, re.M)
        self.assertCountEqual(names, self.meta["changes"])
        for name, pair in zip(names, hashes, strict=True):
            rows = self.meta["changes"][name]
            self.assertEqual([h.decode() for h in pair], [r[1] if r else "0"*40 for r in rows], name)
        retired = self.meta["retired"]
        self.assertEqual(len(retired), 26)
        self.assertTrue(retired.keys().isdisjoint(names))
        for filename in ("JSProtocol.cpp", "JSProtocol.h", "AccountSecurity.cpp", "AccountSecurity.h"):
            self.assertIn("server/Source/MuServer/GameServer/" + filename, retired)
        for name in ("scenes/v097/Scene_Login.cpp", "scenes/v097/Scene_CharSelect.cpp",
                     "net/Reconnect.cpp", "ui/AccountWindow.cpp", "game/core/Game_EnterWorldTick.cpp"):
            self.assertIn("client/src/" + name, retired)
        self.assertNotIn(b"GIT binary patch", raw)
        self.assertNotIn(b"Binary files ", raw)

    def test_tower_assets(self):
        old = read(V72 / "client.json")
        removed = self.meta["assets"]
        moves = self.meta["move"]
        self.assertEqual((len(removed), len(moves), len(self.files)), (316, 11, 1551))
        self.assertEqual(old.keys() - self.files.keys(), removed.keys())
        self.assertEqual(self.files.keys() - old.keys(), set(moves.values()))
        for name, row in old.items():
            if name in removed:
                self.assertEqual(row, removed[name])
            elif self.files[name] != row:
                self.assertEqual([row, self.files[name]], self.meta["changes"]["client/bin/Client/" + name])
        for src, dst in moves.items():
            self.assertEqual(removed[src], self.files[dst])
            self.assertEqual(Path(src).name, Path(dst).name)
        self.assertFalse(any("/00-Lorencia/" in p or "/ui/login/" in p or p.endswith(".mp3") for p in self.files))
        self.assertEqual(sum(p.lower().endswith(".wav") for p in self.files), 65)
        self.assertEqual(sum(p.lower().endswith(".ozj") for p in self.files), 622)
        size = sum(r[0] for r in self.files.values()) - self.files["Content/player/base/player.bmd"][0] + 1498425
        self.assertEqual(size, 30082742)
        self.assertEqual(set(self.meta["terrain"]), {"server/MuServer/Data/Terrain/Terrain1.att"})
