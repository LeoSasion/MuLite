import unittest
from check_asset_delta import compare, CHUNK, FLOOR, at_most_four


class AssetDelta(unittest.TestCase):
    def test_only_bridge_the_two_narrowest_gaps(self):
        spans = [(0, 1), (7, 11), (12, 17), (25, 30), (32, 35), (45, 53)]
        self.assertEqual(at_most_four(spans), [(0, 1), (7, 17), (25, 35), (45, 53)])

    def test_shifted_content_and_short_tail(self):
        old = {"b": [CHUNK + 9, "same"]}
        new = {"a": [1, "new"], "c": [CHUNK + 9, "same"]}
        self.assertEqual(compare(old, new), (CHUNK + 10, [(0, 1)], [(0, CHUNK + 10)]))

    def test_masked_and_same_length(self):
        old = {"a": [6, "a"], "b": [6, "old"], FLOOR: [13, "masked"]}
        new = {"a": [6, "a"], "b": [6, "new"], FLOOR: [13, "masked"]}
        self.assertEqual(compare(old, new), (25, [(0, 13), (19, 25)], [(0, 25)]))

    def test_moved_whole_block(self):
        old = {"a": [CHUNK, "first"], "b": [CHUNK, "second"]}
        new = {"a": [CHUNK, "second"], "b": [CHUNK, "first"]}
        self.assertEqual(compare(old, new), (2 * CHUNK, [], []))


if __name__ == "__main__":
    unittest.main()
