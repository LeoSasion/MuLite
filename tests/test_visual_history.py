"""Small fixtures for the strict per-frame gate and the pinned reference."""
import contextlib
import io
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import check_visual_history as history


class History(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.start, self.next = (Path(folder.name) / name for name in ("start", "next"))
        groups = patch.object(history, "GROUPS", {"test": 1})
        groups.start()
        self.addCleanup(groups.stop)
        for root in (self.start, self.next):
            for side in ("original", "current"):
                self.write(root, side, 0)

    def write(self, root, side, altered, lit=10):
        path = root / "test" / side / "one.ppm"
        path.parent.mkdir(parents=True, exist_ok=True)
        # An extra 90 black pixels must not dilute the foreground difference.
        path.write_bytes(b"P6\n100 1\n255\n" + b"\2\1\1"*altered +
                         b"\1\1\1"*(lit-altered) + b"\0\0\0"*(100-lit))

    def check(self):
        output = io.StringIO()
        with contextlib.redirect_stderr(io.StringIO()):
            history.summarize([("first", self.start), ("second", self.next)], output)
        return output.getvalue()

    def test_below_threshold(self):
        for root in (self.start, self.next):
            self.write(root, "original", 0, 11)
            self.write(root, "current", 1, 11)
        self.assertEqual(2, self.check().count(",1,11,9.09090909,"))

    def test_exactly_ten_percent_fails(self):
        self.write(self.next, "current", 1)
        with self.assertRaisesRegex(ValueError, "at least 10%"):
            self.check()

    def test_reference_cannot_move_with_result(self):
        for side in ("original", "current"):
            self.write(self.next, side, 2)
        with self.assertRaisesRegex(ValueError, "reference changed"):
            self.check()

    def test_missing_frame(self):
        (self.next / "test/current/one.ppm").unlink()
        with self.assertRaisesRegex(ValueError, "Expected 1"):
            self.check()

    def test_empty_frame(self):
        for root in (self.start, self.next):
            for side in ("original", "current"):
                self.write(root, side, 0, 0)
        with self.assertRaisesRegex(ValueError, "empty"):
            self.check()


if __name__ == "__main__":
    unittest.main()
