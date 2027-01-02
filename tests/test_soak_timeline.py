"""Timeline follower startup and validation, without real-time waits."""
import io
from pathlib import Path
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import Mock, patch

import check_soak

HEADER = "tick,wall_us,cpu_us\n"


class Timeline(unittest.TestCase):
    def test_follow_partial(self):
        source = Mock()
        source.readline.side_effect = ["", "tick,wa", "", "ll_us,cpu_us\n", "1,0,", "50000\n",
                                       "2,50001,1\n", "3,0,50001\n", "4,7,9\n"]
        with patch.object(check_soak.time, "sleep") as sleep:
            self.assertEqual(list(check_soak.targets(source, 4)), [(2, 1), (3, 1), (4, 0)])
            self.assertEqual(sleep.call_count, 4)

    def test_creation_race(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder)/"runtime.csv"
            args = SimpleNamespace(follow_ticks=1, revisit_timeline=path)
            with patch.object(check_soak.time, "sleep", side_effect=lambda _: path.write_text(HEADER+"1,0,0\n")), \
                    patch.object(check_soak.subprocess, "Popen") as start:
                proc = start.return_value.__enter__.return_value
                proc.stdin = io.StringIO()
                proc.returncode = 0
                check_soak.replay_timeline(args, folder)
                self.assertEqual(proc.stdin.getvalue(), "1 0\n")

    def test_reject_invalid(self):
        for text in ["", HEADER, "incorrect\n", HEADER+"1,0,0", HEADER+"2,0,0\n", HEADER+"1,0,-1\n"]:
            with self.subTest(text=text), self.assertRaises(ValueError):
                list(check_soak.targets(io.StringIO(text), None))
        with self.assertRaises(TimeoutError):
            list(check_soak.targets(io.StringIO(""), 1, deadline=-1))
        with self.assertRaises(ValueError):
            list(check_soak.targets(io.StringIO("bad header\n"), 1))


if __name__ == "__main__":
    unittest.main()
