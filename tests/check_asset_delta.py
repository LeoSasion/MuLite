#!/usr/bin/env python3
"""Model B04 from two release/client.json files, without fetching any assets.

Layout assumption: concatenate paths in lexical order, without gaps. No emitted
span is safe to request without actual pack offsets and whole-pack validation.
The current gateway serves raw bytes for Range and may gzip whole responses.
"""
import argparse
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from stage_client import FLOOR, load_manifest

CHUNK = 128 * 1024


def layout(files):
    offset = 0
    for name, (size, digest) in sorted(files.items()):
        # Floor1.mlt has a masked digest. Never infer equal raw RGB bytes.
        identity = None if name == FLOOR else (size, digest)
        if size:
            yield offset, offset + size, identity
            offset += size


def chunks(files):
    """Match a block only if all file identities and subranges agree."""
    parts = []
    for start, end, identity in layout(files):
        pos = start
        while pos < end:
            stop = min(end, (pos // CHUNK + 1) * CHUNK)
            parts.append((identity, pos - start, stop - pos))
            if stop % CHUNK == 0:
                yield stop - CHUNK, stop, tuple(parts)
                parts.clear()
            pos = stop
    if parts:
        yield end - end % CHUNK, end, tuple(parts)


def ranges(intervals):
    spans = []
    for start, end in intervals:
        if spans and spans[-1][1] == start:
            spans[-1] = spans[-1][0], end
        else:
            spans.append((start, end))
    return spans


def at_most_four(spans):
    """Minimize raw bytes at the cost of fetching unchanged gaps."""
    if len(spans) <= 4:
        return spans
    # Only the three largest gaps between missing spans must stay open.
    gaps = sorted(range(1, len(spans)), key=lambda i: spans[i][0] - spans[i-1][1])
    cuts = [0] + sorted(gaps[-3:]) + [len(spans)]
    return [(spans[i][0], spans[j-1][1]) for i, j in zip(cuts, cuts[1:])]


def compare(before, after):
    old = {key for _, _, key in layout(before) if key}
    missing = ranges((a, b) for a, b, key in layout(after) if key not in old)
    blocks = {key for _, _, key in chunks(before) if all(row[0] for row in key)}
    changed = ranges((a, b) for a, b, key in chunks(after) if key not in blocks)
    total = sum(size for size, _ in after.values())
    return total, missing, changed


def summarize(total, spans):
    n = sum(b - a for a, b in spans)
    fallback = len(spans) > 4 or n * 4 > total * 3
    return f"{n} B / {len(spans)} spans, full fallback={fallback}"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("before", type=Path)
    parser.add_argument("after", type=Path)
    args = parser.parse_args()
    old = load_manifest(args.before)
    new = load_manifest(args.after)
    total, files, blocks = compare(old, new)
    print(f"Target {len(new)} entries, {total} B. Model raw bytes only.")
    print("File identities:", summarize(total, files))
    print("File identities merged:", summarize(total, at_most_four(files)))
    print("128 KiB blocks:", summarize(total, blocks))
