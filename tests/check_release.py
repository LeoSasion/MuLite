#!/usr/bin/env python3
"""Check the release against its patch headers and asset records without fetching upstream."""
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from stage_client import FLOOR, entries, fingerprint, load_manifest, safe


def unique(pairs):
    result = {}
    for name, value in pairs:
        if name in result:
            raise ValueError(f"Duplicate manifest key: {name}")
        result[name] = value
    return result


def check_diff(name, part, change):
    before = change["before"]
    old_size, old = (0, "0" * 40) if before is None else before
    new_size, new = change["after"]
    mode = change["mode"]
    if (mode not in ("100644", "100755") or
            not all(re.fullmatch(r"[0-9a-f]{40}", oid) for oid in (old, new))):
        raise ValueError(f"Invalid mode or object ID: {name}")
    lines = [f"a/{name} b/{name}"]
    if before is None:
        lines.append(f"new file mode {mode}")
    lines.append(f"index {old}..{new}" + (f" {mode}" if before else ""))
    lines.extend(["--- a/" + name if before else "--- /dev/null", "+++ b/" + name])
    header, sep, body = part.partition(b"\n@@ ")
    if not body or header.decode().replace("\t\n", "\n").rstrip("\t") != "\n".join(lines):
        raise ValueError(f"Patch path, mode or object ID mismatch: {name}")

    # The unshown bytes must be unchanged. Verify full Git IDs too when all
    # lines are present. Split on LF only so CRLF and missing final LF survive.
    left, right = bytearray(), bytearray()
    rows = re.compile(rb"^([ +-])(.*\n)(\\ No newline at end of file\n)?", re.M)
    for match in rows.finditer(sep + body):
        sign, row, no_lf = match.groups()
        if no_lf:
            row = row[:-1]
        if sign != b"+":
            left.extend(row)
        if sign != b"-":
            right.extend(row)
    gap = old_size - len(left)
    if gap < 0 or gap != new_size - len(right):
        raise ValueError(f"Byte count mismatch: {name}")
    if not gap and ((before and fingerprint(name, left) != old) or fingerprint(name, right) != new):
        raise ValueError(f"Complete patch content mismatch: {name}")
    return gap == 0


def check(release):
    m = json.loads(safe(release / "manifest.json").read_text("utf-8"), object_pairs_hook=unique)
    client = load_manifest(release / "client.json")
    if not re.fullmatch(r"[0-9a-f]{40}", m["upstream"]):
        raise ValueError("Invalid upstream commit ID")
    entries(m["inputs"].items())
    entries(m["remove"].items())
    for path in m["inputs"].keys() & m["remove"].keys():
        if m["inputs"][path] != m["remove"][path]:
            raise ValueError(f"Input and removal records disagree: {path}")
    paths = set(m["moves"].values())
    for section in ("changes", "copies", "moves", "generated", "remove", "inputs", "patches"):
        paths.update(m[section])
    for path in paths:
        if re.search(r"[\\:\x00-\x1f]", path) or any(
                part.lower() in ("", ".", "..", ".git") for part in path.split("/")):
            raise ValueError(f"Unexpected release path: {path!r}")
    patches = {p.relative_to(release).as_posix() for p in release.rglob("*.patch")}
    if patches != m["patches"].keys():
        raise ValueError(f"Patch set differs: {patches ^ m['patches'].keys()}")
    bundle = bytearray()
    for name, digest in m["patches"].items():
        data = safe(release / name).read_bytes()
        if hashlib.sha256(data).hexdigest() != digest:
            raise ValueError(f"Patch SHA-256 mismatch: {name}")
        # Check each boundary before concatenating the patches for one Git call.
        if not data.startswith(b"diff --git ") or not data.endswith(b"\n"):
            raise ValueError(f"Empty or truncated patch: {name}")
        bundle.extend(data)

    # Have Git parse hunk counts and target names, including names with spaces.
    output = subprocess.check_output(["git", "apply", "--numstat", "-z"], cwd=ROOT, input=bundle)
    names = [entry.split(b"\t", 2)[2].decode() for entry in output.split(b"\0") if entry]
    if len(names) != len(set(names)) or set(names) != m["changes"].keys():
        raise ValueError("Duplicate, missing or undeclared patch targets")
    parts = re.split(rb"^diff --git ", bundle, flags=re.M)[1:]
    complete = sum(check_diff(n, part, m["changes"][n]) for n, part in zip(names, parts, strict=True))

    check_outputs(m, client)
    print(f"PASS {len(patches)} patches, {len(names)} targets ({complete} complete), {len(client)} client entries")


def check_outputs(m, client):
    targets = set(m["moves"].values())
    if not m["moves"].keys() <= m["remove"].keys():
        raise ValueError("Move without source record")
    if len(targets) != len(m["moves"]) or targets & m["remove"].keys():
        raise ValueError("Duplicate or retired move destination")
    for src, dst in m["moves"].items():
        if dst in m["changes"] and m["changes"][dst]["before"] != m["remove"][src]:
            raise ValueError(f"Move baseline mismatch: {dst}")

    prefix = "client/bin/Client/"
    shared = {name: change["after"] for name, change in m["changes"].items()}
    outputs = shared.keys() | m["generated"].keys() | m["copies"].keys()
    if (len(outputs) != len(shared) + len(m["generated"]) + len(m["copies"]) or
            outputs & m["remove"].keys()):
        raise ValueError("Overlapping release output or retired path")
    shared.update(m["generated"])
    for name, source in m["copies"].items():
        raw = m["inputs"][source]
        # The installer repacks these two formats before publishing.
        shared[name] = None if name.lower().endswith((".bmd", ".ozj")) else raw
    for path, expected in shared.items():
        if not path.startswith(prefix):
            continue
        name = path[len(prefix):]
        actual = client[name]
        if name == FLOOR:
            actual = [actual[0], None]  # install.py checks length, client.json masks RGB
        if expected is not None and expected != actual:
            raise ValueError(f"Client resource mismatch: {name}")
    # Every shipped model needs either a direct input or an explicit copy source.
    sources = m["inputs"].keys() | m["copies"].keys()
    for name in client:
        if name.lower().endswith(".bmd") and prefix + name not in sources:
            raise ValueError(f"Model lacks an input record: {name}")
        if prefix + name in m["remove"]:
            raise ValueError(f"Retired asset in client manifest: {name}")


if __name__ == "__main__":
    try:
        check(ROOT / "release")
    except (ValueError, OSError, KeyError, TypeError, subprocess.CalledProcessError) as exc:
        sys.exit(f"Release check failed: {exc}")
