"""Use a temporary local Git remote. No network or game assets required."""
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

from tools import prepare


class PrepareTest(unittest.TestCase):
    def test_sparse_download(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            source, target = root / "origin", root / "Mu-Linux"
            source.mkdir()

            def git(*args, cwd=source):
                return subprocess.check_output(["git", "-C", cwd, *args]).decode().strip()

            git("init", "-q")
            git("config", "uploadpack.allowFilter", "true")
            git("config", "uploadpack.allowAnySHA1InWant", "true")
            keep = ["client/CMakeLists.txt", "server/CMakeLists.txt",
                    "client/bin/Client/Content/map/maps.toml",
                    "client/bin/Client/Content/audio/sound/effect/hit.wav"]
            skip = [prepare.MUSIC.decode() + "test.dat", "client/test.Mp3"]
            for path in keep + skip:
                file = source / path
                file.parent.mkdir(parents=True, exist_ok=True)
                file.write_text(path)
            git("add", ".")
            git("-c", "user.name=test", "-c", "user.email=test@example.com", "commit", "-qm", "test")
            pin = git("rev-parse", "HEAD")
            skipped = {git("rev-parse", f"HEAD:{name}") for name in skip}
            with patch.object(prepare, "UPSTREAM", source.as_uri()), patch.object(prepare, "PIN", pin):
                prepare.prepare(target)
                self.assertEqual(git("rev-parse", "HEAD", cwd=target), pin)
                self.assertEqual(set(git("ls-files", cwd=target).splitlines()), set(keep))
                self.assertTrue(all((target / p).read_text() == p for p in keep))
                self.assertFalse(any((target / p).exists() for p in skip))
                missing = git("rev-list", "--objects", "--missing=print", "HEAD", cwd=target)
                self.assertEqual({s[1:] for s in missing.splitlines() if s.startswith("?")}, skipped)
                with self.assertRaises(ValueError):
                    prepare.prepare(target)
