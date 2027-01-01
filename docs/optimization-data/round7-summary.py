#!/usr/bin/env python3
"""Recompute paired CPU medians and slow-step counts from the archived CSVs."""
import csv
from collections import defaultdict
from pathlib import Path
from statistics import median


def read(name):
    with Path(__file__).with_name(f"round7-{name}.csv").open(encoding="utf-8", newline="") as source:
        return list(csv.DictReader(source))


def show(label, pairs, count):
    if len(pairs) != count or min(a for a, _ in pairs) <= 0:
        raise ValueError(f"Invalid or incomplete sample for {label}")
    before = median(a for a, _ in pairs)
    after = median(b for _, b in pairs)
    change = median(100 * (b / a - 1) for a, b in pairs)
    wins = sum(a > b for a, b in pairs)
    print(f"{label:25} {before:10.3f} {after:10.3f} {change:+7.1f}%  {wins}/{count}")


def compare(name, build, variant, group, values, unit, count):
    rows = read(name)
    for value in values:
        pairs = [(float(r["old_" + unit]), float(r["new_" + unit]))
                 for r in rows if r[build] == variant and r[group] == str(value)]
        show(f"{variant} {group} {value} {unit}", pairs, count)


def allocator():
    # Join by input and round. Exclude the extra 512 empty lookups.
    samples = defaultdict(dict)
    for row in read("reuse-actual"):
        key = tuple(int(row[k]) for k in ("live", "burst", "reused", "seed", "round"))
        name = row["build"]
        if name in samples[key]:
            raise ValueError(f"Duplicate {key} {name}")
        samples[key][name] = sum(int(row[k + "_ns"]) for k in ("capture", "spawn", "restore")) / 1000
    if len(samples) != 12 * 192:
        raise ValueError("Incomplete allocator measurements")
    for live in (128, 1024, 4096):
        for count in (16, 64):
            for reused, label in enumerate(("new", "tail")):
                for build in ("cursor", "control"):
                    pairs = [(s["compact"], s[build]) for key, s in samples.items()
                             if key[:3] == (live, count, reused)]
                    show(f"{live} {label} {count} {build} us", pairs, 192)


def cold_capture():
    # Profiles 4, 5 and 6 all publish a full pool before retiring slots.
    rows = read("fx-cold")
    if len(rows) != 168 or any(r[side + suffix] != r["old_" + side + suffix]
                               for r in rows for side in ("begin", "end")
                               for suffix in ("_bytes", "_calls")):
        raise ValueError("Cold capture samples or allocations differ")
    for first in ("all", "0", "1"):
        pairs = [(float(r["old_end_us"]), float(r["end_us"])) for r in rows
                 if int(r["profile"]) >= 4 and first in ("all", r["flipped"])]
        show(f"full end flipped={first} us", pairs, 72 if first == "all" else 36)
    mixed = read("fx-soak")
    for phase in ("begin", "end", "apply"):
        slow = [r for r in mixed if float(r[phase + "_us"]) > 50000]
        allocations = sum(int(r[phase + "_calls"]) > 0 for r in slow)
        print(phase, "CPU over 50 ms", len(slow), "including allocations", allocations)


def slow_steps():
    # Window maxima and counts can be combined. Percentiles cannot.
    print("workload  elapsed_s  peak_RSS_KiB  last_RSS_KiB  wall_max_us  wall_over_50ms")
    for name in ("actor-soak", "fx-soak", "pose-soak", "runtime", "runtime-cpu", "revival", "duel"):
        rows = read(name)
        rss = [int(r["rss_kib"]) for r in rows]
        if "wall_us" in rows[0]:
            times = [float(r["wall_us"]) for r in rows]
            slow = sum(t > 50000 for t in times)
        else:
            times = [float(r["max_us"]) for r in rows]
            slow = sum(int(r["over_50ms"]) for r in rows)
        print(name, rows[-1]["elapsed_s"], max(rss), rss[-1], max(times), slow)
    before, after = read("runtime"), read("runtime-cpu")
    keys = ("tick", "routes", "successful", "packets", "resets")
    if len(before) != 30 or len(after) != 30 or any(
            a[k] != b[k] for a, b in zip(before, after) for k in keys):
        raise ValueError("Runtime replay counters differ")
    worst = max(after, key=lambda r: int(r["max_us"]))
    print("Worst profiled tick, wall us, CPU us",
          worst["worst_wall_tick"], worst["max_us"], worst["cpu_at_worst_wall_us"])
    for name in ("cpu_over_50ms", "both_over_50ms"):
        print(name, sum(int(r[name]) for r in after))


if __name__ == "__main__":
    print("sample                        before      after   paired   faster")
    compare("actor-paired", "change", "net", "profile", range(6), "us", 32)
    for variant in ("all", "control", "increment"):
        compare("fx-focus", "build", variant, "pattern", (11, 13, 14, 15, 17), "us", 192)
    compare("pose-lanes", "build", "lanes", "scenario",
            ("idle", "running", "combat", "paladin", "mounted"), "ns", 168)
    allocator()
    cold_capture()
    slow_steps()
