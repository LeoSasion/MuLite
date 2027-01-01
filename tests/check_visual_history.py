#!/usr/bin/env python3
"""Recheck full --floor captures from check_visual_suite.py against one reference."""
import argparse
import csv
import hashlib
from pathlib import Path
import re
import sys

from check_rigid import compare

GROUPS = {"gear": 8, "effects": 52, "terrain": 18, "installed": 18, "gl": 20}


def captures(root, side):
    result = {}
    for group, count in GROUPS.items():
        paths = sorted((root / group / side).glob("*.ppm"))
        if len(paths) != count:
            raise ValueError(f"Expected {count} {group}/{side} frames under {root}")
        for path in paths:
            result[(group, path.name)] = path
    return result


def summarize(stages, stream):
    writer = csv.writer(stream, lineterminator="\n")
    writer.writerow(["stage", "group", "frame", "changed_pixels", "union_pixels",
                     "percent", "original_sha256", "current_sha256"])
    fixed = captures(stages[0][1], "original")
    baseline = {key: path.read_bytes() for key, path in fixed.items()}
    original_hashes = {k: hashlib.sha256(data).hexdigest() for k, data in baseline.items()}
    scores = {}
    labels = set()
    for label, root in stages:
        if not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9_.-]*", label) or label in labels:
            raise ValueError(f"Invalid or repeated stage name: {label}")
        labels.add(label)
        local = captures(root, "original")
        current = captures(root, "current")
        if local.keys() != fixed.keys() or current.keys() != fixed.keys():
            raise ValueError(f"{label}: frame names changed")
        worst, matched = (0, ""), 0
        for key, reference in baseline.items():
            if local[key].read_bytes() != reference:
                raise ValueError(f"{label}: reference changed for {key}")
            frame = current[key].read_bytes()
            digest = hashlib.sha256(frame).hexdigest()
            # Reuse a result only for the same frame, original and output.
            pair = key, digest
            if pair not in scores:
                scores[pair] = compare(reference, frame)
            changed, union = scores[pair]
            percent = 100 * changed / union
            writer.writerow([label, *key, changed, union, f"{percent:.8f}", original_hashes[key], digest])
            if changed * 10 >= union:
                raise ValueError(f"{label}: {key} changed by at least 10%")
            if percent > worst[0]:
                worst = percent, "/".join(key)
            matched += changed == 0
        print(f"{label}: {len(fixed)} passed, {matched} identical, max {worst[0]:.8f}% {worst[1]}",
              file=sys.stderr)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stage", nargs=2, action="append", required=True,
                        metavar=("LABEL", "DIR"), help="repeat in order, starting with the original run")
    args = parser.parse_args()
    summarize([(label, Path(folder)) for label, folder in args.stage], sys.stdout)
