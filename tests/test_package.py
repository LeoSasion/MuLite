"""Cross-check source and client manifests without downloading the game."""
import csv
import json
from pathlib import Path
import re
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
BASE = ROOT / "MuLite-V7.1"
DELTA = ROOT / "MuLite-V7.2"


def rows(name):
    with (DELTA / name).open(encoding="utf-8-sig", newline="") as stream:
        return list(csv.reader(stream))[1:]


class PackageTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.data = json.loads((DELTA / "upgrade.json").read_text("utf-8"))
        cls.client = json.loads((DELTA / "client.json").read_text("utf-8"))

    def test_delta(self):
        patch = DELTA / "update.patch"
        sha = subprocess.check_output(["git", "hash-object", "--no-filters", patch]).decode().strip()
        self.assertEqual(sha, self.data["patch"])
        stats = subprocess.check_output(["git", "apply", "--numstat", "-z", patch], cwd=ROOT)
        names = [row.split(b"\t", 2)[2].decode() for row in stats.split(b"\0") if row]
        hashes = re.findall(rb"^index ([0-9a-f]{40})\.\.([0-9a-f]{40})", patch.read_bytes(), re.M)
        self.assertEqual(len(names), 51)
        self.assertCountEqual(names, self.data["changes"])
        for name, pair in zip(names, hashes, strict=True):
            expected = [r[1] if r else "0" * 40 for r in self.data["changes"][name]]
            self.assertEqual([h.decode() for h in pair], expected, name)
            if name.startswith("client/bin/Client/"):
                manifest_name = name.removeprefix("client/bin/Client/")
                self.assertEqual(self.client[manifest_name], self.data["changes"][name][1])

    def test_patch_chain(self):
        v4 = BASE / "base/base/base/base"
        versions = [v4 / "maps/client/from-upstream.patch", v4 / "maps/server.patch",
                    v4 / "npc.patch", v4.parent / "pk.patch", BASE / "base/base/lite.patch",
                    BASE / "base/classic.patch", BASE / "cleanup.patch", DELTA / "update.patch", ROOT / "MuLite-V7.3/update.patch"]
        latest = {}
        for patch in versions:
            stats = subprocess.check_output(["git", "apply", "--numstat", "-z", patch], cwd=ROOT)
            names = [row.split(b"\t", 2)[2].decode() for row in stats.split(b"\0") if row]
            hashes = re.findall(rb"^index ([0-9a-f]{40})\.\.([0-9a-f]{40})", patch.read_bytes(), re.M)
            self.assertTrue(names, patch)
            for name, (before, after) in zip(names, hashes, strict=True):
                if name in latest:
                    self.assertEqual(latest[name], before, f"{patch.name} {name}")
                latest[name] = after
        retired = json.loads((ROOT / "MuLite-V7.3/upgrade.json").read_text("utf8"))["retired"]
        for name, (_, oid) in retired.items():
            if name in latest:
                self.assertEqual(latest[name].decode(), oid, name)
            latest[name] = b"0" * 40
        self.assertEqual(len(latest), 623)

    def test_upgrade_input(self):
        base = json.loads((BASE / "client.json").read_text("utf-8"))
        self.assertEqual(len(base), 2023)
        self.assertEqual(base.keys() - self.client.keys(), self.data["assets"].keys())
        self.assertEqual(self.client.keys() - base.keys(), set(self.data["move"].values()))
        for name, record in base.items():
            if name in self.data["assets"]:
                self.assertEqual(record, self.data["assets"][name], name)
            elif record != self.client[name]:
                key = f"client/bin/Client/{name}"
                self.assertEqual(self.data["changes"][key], [record, self.client[name]], name)

    def test_assets(self):
        before, moved = self.data["assets"], self.data["move"]
        self.assertEqual((len(before), len(moved), len(self.client)), (172, 5, 1856))
        self.assertFalse(before.keys() & self.client.keys())
        records = rows("assets.csv")
        self.assertCountEqual([row[1] for row in records], before)
        for action, src, size, dst in records:
            self.assertEqual(int(size), before[src][0])
            self.assertEqual(dst, moved.get(src, ""))
            self.assertEqual(action, "迁移" if dst else "删除")
            if dst:
                self.assertEqual(self.client[dst], before[src])
        self.assertEqual(sum(k.lower().endswith(".wav") for k in self.client), 65)
        self.assertFalse(any("/music/" in k.lower() or k.lower().endswith(".mp3") for k in self.client))
        textures = {k: v[0] for k, v in self.client.items() if k.lower().endswith(".ozj")}
        self.assertEqual(len(textures), 744)
        self.assertEqual(textures, {r[1]: int(r[2]) for r in rows("OZJ.csv")})

    def test_inventory_audit(self):
        inventory = rows("weapons.csv")
        removed = {int(row[2]) for row in inventory if "删除" in row[6]}
        kept = [int(row[5]) for row in inventory if row[6] == "保留"]
        self.assertEqual((len(removed), len(kept), min(kept)), (53, 28, 56))
        query = (DELTA / "audit_inventory.sql").read_text("utf-8")
        ids = re.search(r"item_id IN \(([\d, ]+)\)", query).group(1)
        self.assertEqual(removed, {int(num) for num in ids.split(",")})
