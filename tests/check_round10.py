#!/usr/bin/env python3
"""Recompute CPU comparisons and check the archived Round 10 evidence offline."""
import argparse
import csv
from collections import defaultdict
from pathlib import Path
from statistics import median

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / "docs/optimization-data/round10"


def read(name):
    with (DATA / (name + ".csv")).open() as file:
        return list(csv.DictReader(file))


def groups(rows, *cols):
    result = defaultdict(list)
    for row in rows:
        result[tuple(row[k] for k in cols)].append(row)
    return result


def paired(rows, a, b):
    before = [float(r[a]) for r in rows]
    after = [float(r[b]) for r in rows]
    assert min(before) > 0 and min(after) > 0
    return median(100*(y/x-1) for x, y in zip(before, after))


def report(name, rows, keys, a, b):
    for case, seq in groups(rows, *keys).items():
        pct = paired(seq, a, b)
        control = paired(seq, a, "control_ns")
        wins = sum(float(r[b]) < float(r[a]) for r in seq)
        print(f"{name:14s} {'/'.join(case):10s} {pct:+7.2f}% control {control:+7.2f}% {wins:3d}/{len(seq)}")


def captures():
    table = read("index-capacity")
    assert len(table) == 15
    for r in table:
        for prefix in ("", "new_"):
            assert int(r[prefix+"key_bytes"]) == int(r[prefix+"fixed_bytes"]) + int(r[prefix+"table_bytes"])
    assert table[5]["key_bytes"] == table[-1]["key_bytes"] == "131072"
    assert table[5]["new_key_bytes"] == table[-1]["new_key_bytes"] == "44768"
    for name, start, n, candidate in [
        ("burst", 3701, 36, "fastout"), ("node-burst", 6101, 32, "guard"),
        ("live-on", 1751, 28, "current"), ("live-off", 1751, 28, "current"),
        ("restore-off", 1751, 32, "current"), ("retire", 3901, 32, "guard"),
        ("mixed", 5101, 64, "fastout"), ("interleaved", 7101, 112, "fastout"),
        ("node-mixed", 6201, 32, "guard"), ("scope-on", 4201, 32, "guard"),
        ("scope-off", 4101, 32, "guard"),
    ]:
        rows = read(name)
        mixed = "profile" in rows[0]
        if mixed:
            keys = ["profile"]
            cases = {(i,) for i in range(14)}
        elif name == "retire":
            keys = ["live", "order"]
            cases = {(i, j) for i in (128, 1024, 4096) for j in range(4)}
        else:
            keys = ["live", "reused", "burst"]
            cases = {(i, j, k) for i in (128, 1024, 4096) for j in (0, 1) for k in (16, 64)}
        by_seed = groups(rows, "seed")
        assert {int(k[0]) for k in by_seed} == set(range(start, start+n))
        for (seed,), seq in by_seed.items():
            assert len(seq) == len(cases)
            assert {tuple(int(r[k]) for k in keys) for r in seq} == cases
            if "link" in seq[0]:
                assert all(r["link"] == "ABBA"[(int(seed)-start) % 4] for r in seq)
        before = "before_ns" if candidate == "current" else "base_ns"
        report(name, rows, keys[:2], before, candidate+"_ns")


def motion():
    for name, batches in [("motion", [(301, 16, 80), (317, 16, 80)]),
                          ("node-motion", [(210, 8, 48), (411, 16, 64)])]:
        rows = read(name)
        by_seed = groups(rows, "seed")
        assert len(by_seed) == sum(n for _, n, _ in batches)
        for link, (first, n, ticks) in zip("AB", batches):
            for seed in range(first, first+n):
                seq = by_seed[(str(seed),)]
                assert len(seq) == 22 and all(r["link"] == link for r in seq)
                for mode in range(11):
                    both = {r["phase"]: r for r in seq if int(r["mode"]) == mode}
                    for phase, length in (("steady", ticks-20), ("all", ticks)):
                        r = both[phase]
                        assert int(r["ticks"]) == length
                        assert 0 <= int(r["live"]) <= 6000*length
                        if mode >= 5:
                            assert int(r["live"]) == 6000*length
                    assert int(both["steady"]["heights"]) <= int(both["all"]["heights"])
        report(name, [r for r in rows if r["phase"] == "steady"], ["mode"], "reference_ns", "candidate_ns")


def pose():
    pairs = groups(read("pose-pairs"), "cpus", "trace", "live")
    summary = read("pose")
    assert len(pairs) == len(summary) == 54
    for r in summary:
        key = r["cpus"], r["trace"], r["live"]
        seq = pairs.pop(key)
        assert len(seq) == 72 and sum(int(v["team_first"]) for v in seq) == 36
        assert {int(v["seed"]) for v in seq} == set(range(120, 192))
        for clock in ("cpu", "wall"):
            pct = paired(seq, "serial_"+clock+"_ns", "team_"+clock+"_ns")
            assert abs(pct-float(r[clock+"_pct"])) <= .00501
        for v in seq:
            assert (int(v["main_ns"]) > 0) == (r["trace"] == "1" and int(r["live"]) >= 18)
            assert int(v["last_start_ns"]) <= int(v["main_ns"]) + int(v["wait_ns"])
        assert round(median(int(v["wait_ns"]) for v in seq) / 1000, 2) == float(r["wait_us"])
    print("PASS 3888 paired pose samples and 54 summaries")


def long_runs():
    windows = read("runtime")
    prior = read("../round9-runtime-usage")
    assert len(windows) == 120 and len(prior) == 60
    for i, r in enumerate(windows, 1):
        assert int(r["tick"]) == 1500*i
        if i <= 60:
            assert all(r[k] == prior[i-1][k] for k in ("routes", "successful", "packets", "resets"))
    slow = read("slow")
    retries = groups(read("retry"), "tick")
    ticks = [int(r["tick"]) for r in slow]
    assert ticks == sorted(set(ticks)) and 1 <= ticks[0] <= ticks[-1] <= 180000
    for w in windows:
        end = int(w["tick"])
        seq = [r for r in slow if end-1500 < int(r["tick"]) <= end]
        wall = sum(int(v["wall_us"]) > 50000 for v in seq)
        cpu = sum(int(v["cpu_us"]) > 50000 for v in seq)
        assert (wall, cpu, wall+cpu-len(seq)) == tuple(
            int(w[k]) for k in ("over_50ms", "cpu_over_50ms", "both_over_50ms"))
        if wall:
            worst = max(seq, key=lambda r: int(r["wall_us"]))
            assert worst["wall_us"] == w["max_us"] and worst["tick"] == w["worst_wall_tick"]
            assert worst["cpu_us"] == w["cpu_at_worst_wall_us"]
    assert len(slow) == len(retries)
    for r in slow:
        assert max(int(r["cpu_us"]), int(r["wall_us"])) > 50000
        seq = retries.pop((r["tick"],))
        assert [int(v["attempt"]) for v in seq] == list(range(9))
        assert len(groups(seq, "routes", "packets")) == 1
        index = int(r["tick"]) - 1
        assert int(seq[0]["routes"]) == (1 if index % 100 else 12)
        assert int(seq[0]["packets"]) in (range(1, 5) if index % 500 else (280,))
        for v in seq:
            assert sum(int(v[k]) for k in ("reference_ns", "current_ns", "packets_ns", "cape_ns")) <= int(v["cpu_ns"])
    combat = groups(read("combat"), "series")
    spikes = groups(read("combat-slow"), "series")
    for key, total in [("duel", 8193), ("revival", 16390), ("replay", 16390)]:
        seq, v = combat[(key,)], spikes[(key,)]
        assert int(seq[-1]["samples"]) == sum(int(w["window"]) for w in seq) == total
        for col, source, limit in [("over_50ms", "wall_us", 50000), ("over_40ms", "wall_us", 40000),
                                    ("cpu_over_40ms", "cpu_us", 40000)]:
            assert sum(int(w[col]) for w in seq) == sum(int(r[source]) > limit for r in v)
    assert [r["sample"] for r in spikes["revival",]] == [r["sample"] for r in spikes["replay",]]
    load = groups(read("mixed-soak"), "series")
    outliers = groups(read("mixed-slow"), "series")
    assert len(load) == len(outliers) == 4
    steps = [int(r["step"]) for r in outliers["base",]]
    assert steps == sorted(set(steps)) and 1 <= steps[0] <= steps[-1] <= 5124
    for name, seq in load.items():
        assert [int(r["end"]) for r in seq] == list(range(42, 5125, 42))
        for a, b in zip(seq, load["base",]):
            assert all(a[k] == b[k] for k in ("live", "births", "reused", "reset", "globals", "generation", "paired"))
        assert [int(r["step"]) for r in outliers[name]] == steps
        for a, b in zip(outliers[name], outliers["base",]):
            assert all(a[k] == b[k] for k in ("profile", "live", "births", "reused", "reset", "globals", "generation", "paired"))
            assert int(a["capture_ns"]) + int(a["restore_ns"]) == int(a["pair_ns"]) <= int(a["step_cpu_ns"])
        for col in ("cpu", "wall", "pair"):
            src = "pair_ns" if col == "pair" else "step_"+col+"_ns"
            assert sum(int(r[col+"_over50"]) for r in seq) == sum(int(v[src]) > 50000000 for v in outliers[name])
    print(f"PASS 180000 ticks, {len(slow)} slow inputs, 40973 combat events and four mixed replays")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run without -O to enable evidence checks")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--captures-only", action="store_true")
    args = parser.parse_args()
    captures()
    if not args.captures_only:
        motion()
        pose()
        long_runs()
