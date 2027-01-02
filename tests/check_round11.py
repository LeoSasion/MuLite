#!/usr/bin/env python3
"""Check archived CPU experiments and recompute paired summaries without running the game."""
import argparse
import csv
from collections import defaultdict
from pathlib import Path
from statistics import median

DATA = Path(__file__).resolve().parents[1]/"docs/optimization-data/round11"
CLOCKS = ("reference", "candidate", "control")


def read(name):
    with (DATA/(name+".csv")).open() as file:
        return list(csv.DictReader(file))


def pct(before, after):
    return median(100*(y/x-1) for x, y in zip(before, after))


def summary(label, values):
    a, b, c = [[float(v[k+"_ns"]) for v in values] for k in CLOCKS]
    print(f"{label:36s} n={len(a):3d} {median(a)/1000:8.2f} -> {median(b)/1000:8.2f} us "
          f"{pct(a,b):+7.2f}% (control {pct(a,c):+6.2f}%, faster {sum(y<x for x,y in zip(a,b))})")


def experiment(file, first, n, steps, labels, cases, show, link="ABBA"):
    cape = file.startswith("cape")
    impact = file.startswith("impact")
    starts = (0,) if cape or impact else (0, 20)
    labels = labels.split()
    rows = read(file)
    grouped = defaultdict(list)
    workload = {}
    seen = set()
    for v in rows:
        name = v["name"]
        seed, case, start = int(v["seed"]), int(v["case"]), int(v.get("start", 0))
        key = name, seed, case, start
        assert key not in seen, (file, key)
        seen.add(key)
        assert v["link"] == link[(seed-first) % len(link)]
        count = int(v["rounds" if impact else "ticks"])
        assert count == steps-start
        for clock in CLOCKS:
            center = float(v[clock+"_ns"])
            assert 0 < center <= int(v[clock+"_total"])
        if impact:
            assert int(v["births"]) == (21, 672, 1344, 0, 128, 128, 0, 11, 1)[case]
        else:
            keys = ("reset",) if cape else ("live", "heights")
            work = tuple(int(v[k]) for k in keys)
            assert min(work) >= 0 and work[0] <= count*(1 if cape else 6000)
            assert workload.setdefault((seed, case, start), work) == work
        if not start:
            grouped[name, case].append(v)
    expected = {(name, seed, case, start)
                for seed in range(first, first+n) for case in cases for name in labels for start in starts
                if not (file.startswith("holes") and case < 22 and name in ("trim", "unroll"))
                if not (file.startswith("adaptive") and case < 28 and name == "common")}
    assert seen == expected, (file, len(seen), len(expected))
    if cape:
        for name in labels:
            summary(file+"/"+name, [v for v in rows if v["name"] == name])
    elif show:
        for (name, case), values in sorted(grouped.items()):
            summary(f"{file}/{name}/{case}", values)
    print("PASS", file, len(seen)//len(starts)*steps, "steps")


def cape():
    data = read("cape-build")
    assert len(data) == 144
    for name in ("base", "layer", "slim"):
        group = [v for v in data if v["name"] == name]
        assert [int(x["sample"]) for x in group] == list(range(48))
        print(name, group[0]["links"], "links", group[0]["bytes"], "bytes",
              median(float(v["cpu_us"]) for v in group), "us setup")
    for file, first, n, steps, labels in (
            ("pilot", 31, 12, 132, "pinned twoway group rows"),
            ("native", 91, 12, 156, "layer layer2 slim"),
            ("node", 211, 16, 192, "layer slim"),
            ("rows", 151, 16, 144, "clearance gust wind"),
            ("rows-node", 271, 16, 192, "clearance gust wind"),
            ("total", 781, 16, 192, "clearance"),
            ("total-node", 781, 16, 192, "clearance")):
        experiment("cape-"+file, first, n, steps, labels, range(5), False)


def impacts(show):
    experiment("impact-pilot", 131, 24, 24, "dead full impact both", range(7), show)
    experiment("impact-native", 351, 28, 28, "dead full skip", range(9), show)
    experiment("impact-node", 412, 14, 32, "skip full standalone", range(9), show, "S")
    experiment("impact-incremental", 585, 16, 28, "incremental", range(9), show, "B")


def motion(show):
    experiment("motion", 701, 16, 72, "live trim", range(17), show)
    experiment("motion-gaps", 821, 12, 72, "unroll gaps trimskip", range(17), show)
    experiment("motion-node", 901, 12, 100, "trim unroll gaps trimskip", range(17), show)
    for target in ("native", "node"):
        native = target == "native"
        experiment("holes-"+target, 981, 8, 72 if native else 100, "ahead skiprun trim unroll",
                   [*range(17), *range(22, 28)], show)
        experiment("rotation-"+target, 1091 if native else 1131, 12, 66 if native else 92,
                   "result compact dot", range(11), show)
        experiment("spark-"+target, 1201, 16, 84 if native else 112, "spark", range(17), show)
        experiment("common-"+target, 1401, 12, 84 if native else 112, "common", range(17), show)
        experiment("adaptive-"+target, 1601, 10, 78 if native else 100, "adaptive common",
                   [*range(17), *range(28, 32)], show)
        experiment("combined-"+target, 1941, 8, 76 if native else 92, "adaptive",
                   [*range(17), *range(22, 32)], show)


def gear():
    pairs = defaultdict(dict)
    for v in read("pose-gear"):
        row = {k: int(x) for k, x in v.items()}
        key = tuple(row[k] for k in ("cpus", "seed", "live", "frame"))
        batch = row["batch"]
        assert batch in (0, 1) and batch not in pairs[key]
        assert row["order"] in (0, 1) and min(row.values()) >= 0
        pairs[key][batch] = row
    assert set(pairs) == {(cpu, seed, live, frame) for cpu in (1, 2, 4) for seed in range(210, 246)
                          for live in (17, 18, 48, 100, 400) for frame in range(4)}
    groups = defaultdict(list)
    for (cpu, seed, live, frame), pair in pairs.items():
        a, b = pair[0], pair[1]
        assert a["order"]+b["order"] == 1
        assert a["checked_floats"] == b["checked_floats"] > 0
        if frame:
            groups[cpu, live].append([sum(v[k] for k in ("prepare_ns", "consume_ns", "gear_ns"))
                                      for v in (a, b)])
    for key, values in sorted(groups.items()):
        print(f"gear cpus={key[0]} live={key[1]:3d} warm frames {pct(*zip(*values)):+.2f}%")
    print("PASS", len(pairs), "frame pairs")


def runtime():
    windows = read("runtime")
    with (DATA.parent/"round10/runtime.csv").open() as source:
        prior = list(csv.DictReader(source))
    assert len(windows) == 240 and len(prior) == 120
    totals = read("timing")
    assert [v["build"] for v in totals] == ["R10", "layers", "rows"]
    phases = ("reference_ns", "current_ns", "packets_ns", "cape_ns")
    hour = read("hour")
    assert len(hour) == 18
    for line in totals:
        build = line["build"]
        stats = [v for v in windows if v["build"] == build]
        slow = [v for v in read("slow") if v["build"] == build]
        retry = [v for v in read("retry") if v["build"] == build]
        assert len(stats) == (120 if build == "R10" else 60)
        assert int(line["ticks"]) == len(stats)*1500
        partial = {v["metric"]: v for v in hour if v["build"] == build}
        assert set(partial) == {"cpu_us", "wall_us", *phases}
        for k, row in partial.items():
            assert int(row["ticks"]) == 90000
            assert int(row["total"]) == sum(int(w[k+"_sum"]) for w in stats[:60])
            assert 0 <= int(row["wins"])+int(row["ties"]) <= 90000
            assert int(row["p50"]) <= int(row["p95"]) <= int(row["p99"]) <= int(row["peak"])
            if build != "R10":
                assert int(row["p50"]) == int(line[k+"_p50"])
            else:
                assert int(row["ties"]) == 90000
        for w, old in zip(stats, prior):
            assert all(w[k] == old[k] for k in ("tick", "routes", "successful", "packets", "resets"))
            end = int(w["tick"])
            late = [r for r in slow if end-1500 < int(r["tick"]) <= end]
            for p, key in (("", "wall_us"), ("cpu_", "cpu_us")):
                assert int(w[p+"over_50ms"]) == sum(int(r[key]) > 50000 for r in late)
            assert len(late) == int(w["over_50ms"])+int(w["cpu_over_50ms"])-int(w["both_over_50ms"])
            assert sum(int(w[k+"_sum"]) for k in phases) < (int(w["cpu_us_sum"])+1500)*1000
        assert int(line["slow"]) == len(slow) == len({v["tick"] for v in slow})
        assert int(line["cpu_slow"]) == sum(int(v["cpu_us"]) > 50000 for v in slow)
        for v in slow:
            assert max(int(v[k]) for k in ("cpu_us", "wall_us")) > 50000
            assert sum(int(v[k]) for k in phases) < (int(v["cpu_us"])+1)*1000
        for k in ("cpu_us", "wall_us", *phases):
            peak = {"cpu_us": "cpu_max_us", "wall_us": "max_us"}.get(k, k+"_max")
            assert max(int(w[peak]) for w in stats) == int(line[k+"_max"])
            assert sum(int(w[k+"_sum"]) for w in stats) == int(line[k+"_sum"])
        targets = slow if build != "layers" else []
        assert [(v["tick"], int(v["attempt"])) for v in retry] == [
            (s["tick"], attempt) for s in targets for attempt in range(9)]
        for v in retry:
            assert sum(int(v[k]) for k in phases) <= int(v["cpu_ns"])
        for j in range(0, len(retry), 9):
            assert len({(v["routes"], v["packets"]) for v in retry[j:j+9]}) == 1
        print(build, "ticks", line["ticks"], "CPU p50/p99 (us)", line["cpu_us_p50"],
              line["cpu_us_p99"], "slow", len(slow), "retries", len(retry),
              "CPU retries above 50ms", sum(int(v["cpu_ns"]) > 50000000 for v in retry))


def rotations(name, seed, steps):
    totals = read(name)
    assert len(totals) == 5*((steps+99)//100)
    for mode in range(17, 22):
        rows = [r for r in totals if int(r["mode"]) == mode]
        assert [int(v["first"]) for v in rows] == list(range(0, steps, 100))
        for v in rows:
            count = min(100, steps-int(v["first"]))
            assert int(v["ticks"]) == count and int(v["seed"]) == seed
            assert 0 <= int(v["empty"])+int(v["full"]) <= count
            assert int(v["created"]) <= int(v["live"]) <= count*int(v["high"]) <= count*6000
            assert sum(int(v[k]) for k in ("sparks", "primary", "blood", "smoke")) == int(v["live"])
            for k in ("spark", "primary", "blood", "smoke"):
                assert 0 <= int(v[k+"_builds"]) <= int(v[k+"s" if k == "spark" else k])
        live = sum(int(v["live"]) for v in rows)
        builds = sum(int(v[k]) for v in rows for k in v if k.endswith("_builds"))
        print(name, mode, live, builds, f"{100*(1-builds/live):.2f}% reused")


def combat():
    rotations("combat-motion", 403, 9000)
    rotations("combat-final", 1853, 355)
    for event, n in (("duel", 2049), ("revival", 5130)):
        events = read(event)
        assert [int(r["sample"]) for r in events] == list(range(1, n+1))
        assert all(r["event"] == event for r in events)
        print(event, n, "CPU and wall peaks (us)", *(max(int(v[k]) for v in events)
                                                      for k in ("cpu_us", "wall_us")))


def saturated():
    sets = []
    for name in ("seven", "seven-repeat"):
        values = read(name)
        assert [int(r["step"]) for r in values] == list(range(1, 4097))
        assert all(int(v["occupied"]) == 9215 for v in values)
        for key in ("elapsed_s", "process_cpu_s"):
            series = [float(v[key]) for v in values]
            assert series[0] > 0 and series == sorted(series)
        for key in ("cpu_us", "wall_us"):
            series = sorted(float(v[key]) for v in values)
            assert series[0] >= 0
            print(name, key, "p50/p99/max", median(series), series[(99*len(series)-1)//100],
                  series[-1], "over 50ms", sum(t > 50000 for t in series))
        for phase in ("begin", "end", "apply", "reset"):
            for suffix in ("calls", "bytes"):
                counters = [int(v[phase+"_"+suffix]) for v in values]
                assert min(counters) >= 0 and not any(counters[2:])
                print(name, phase, suffix, "first and remaining", counters[0], sum(counters[1:]))
        sets.append(values)
    for key in ("cpu_us", "wall_us"):
        for a, b in (sets, sets[::-1]):
            i = max(range(len(a)), key=lambda j: float(a[j][key]))
            print(key, "peak step", i+1, a[i][key], "other run", b[i][key])
        print(key, "both above 50ms", sum(min(float(x[key]), float(y[key])) > 50000
                                          for x, y in zip(*sets)))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--detail", action="store_true", help="include per-case particle medians")
    args = parser.parse_args()
    if not __debug__:
        parser.error("run with assertions enabled")
    cape()
    impacts(args.detail)
    gear()
    motion(args.detail)
    combat()
    saturated()
    runtime()
    print("PASS Round 11 CPU archives")
