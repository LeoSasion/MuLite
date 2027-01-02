#!/usr/bin/env python3
"""Recompute round 8 CPU and storage comparisons from the retained CSVs."""
import csv
import math
from pathlib import Path
from statistics import median

HERE = Path(__file__).resolve().parent


def load(name):
    with (HERE/f"round8-{name}.csv").open(encoding="utf-8") as stream:
        return list(csv.DictReader(stream))


def paired(label, rows, before, after):
    pairs = [(float(r[before]), float(r[after])) for r in rows if float(r[before]) > 0]
    left, right = zip(*pairs)
    change = median(y/x-1 for x, y in pairs)
    wins = sum(y < x for x, y in pairs)
    print(f"{label:32} {median(left):10.3f} {median(right):10.3f} {change:+8.2%} {wins}/{len(pairs)}")


def actors():
    print("Fixed track bytes")
    tracks = load("tracks")
    for arch in ("native", "wasm"):
        for build in ("base", "track", "both", "reuseB"):
            group = [r for r in tracks if r["arch"] == arch and r["build"] == build]
            assert {r["symbol"] for r in group} == {"characters", "parts", "items", "points"}
            stride, = {int(r["stride"]) for r in group}
            assert sum(int(r["records"]) for r in group) == 5912
            size = sum(int(r["bytes"]) for r in group)
            assert size == stride*5912
            print(arch, build, stride, size)
    traces = load("actor-traces")
    for arch, kind in (("native", "actors"), ("native", "owners"), ("wasm", "actors")):
        group = [r for r in traces if r["arch"] == arch and r["trace"] == kind]
        assert len(group) == 5 and len({(r["sha256"], r["bytes"]) for r in group}) == 1
        print(arch, kind, "matched", group[0]["bytes"])
    data = load("actor-pairs")
    assert len(data) == 2952
    for run, version, count in (("confirm", "track", 28), ("confirm", "both", 28),
                                ("reuse", "reuseB", 24), ("reuse", "overall", 24),
                                ("cli-median", "cli", 12)):
        for scene in "012345":
            rows = [r for r in data if (r["run"], r["change"], r["profile"]) == (run, version, scene)]
            assert len(rows) == count and sum(r["layout"] == "A" for r in rows) == count//2
            paired(f"{version} {scene} capture", rows, "old_capture_us", "new_capture_us")
            paired(f"{version} {scene} apply", rows, "old_us", "new_us")


def reloads():
    data = load("fx-cold")
    assert len(data) == 2016
    for tag, phase, count in (("base:prefix", "end", 32), ("prefix:bounded", "begin", 40)):
        for ids in (["0", "1", "2", "3", "456"] if phase == "end" else list("0123456")):
            rows = [r for r in data if r["versions"] == tag and r["profile"] in ids]
            assert len(rows) == count*len(ids)
            paired(f"{tag} {phase} {ids}", rows, "old_"+phase+"_us", phase+"_us")
            for k in [phase+"_calls", phase+"_bytes"]:
                print(k, *(median(int(r[p+k]) for r in rows) for p in ["old_", ""]))
    ramp = load("fx-ramp")
    for tag in ["base:prefix", "prefix:bounded", "base:bounded"]:
        groups = {}
        for r in ramp:
            if r["build"] == tag:
                key = (r["layout"], r["round"])
                groups.setdefault(key, []).append(r)
        assert len(groups) == (24 if tag == "base:prefix" else 20)
        for group in groups.values():
            assert [int(r["stage"]) for r in group] == list(range(11))
        for phase in ["begin", "end"]:
            keys = [p+phase+"_"+k for p in ("old_", "") for k in ("us", "calls", "bytes")]
            rows = [{k: sum(float(r[k]) for r in g) for k in keys} for g in groups.values()]
            paired("ramp "+tag+" "+phase, rows, *keys[::3])
            print("calls/bytes", *(int(median(r[k] for r in rows)) for k in keys if not k.endswith("_us")))
    for file, tags, size in (("fx-warm", ("base:bounded", "prefix:prefix"), 10),
                             ("fx-sparse", ("base:outline", "base:prefix"), 12)):
        data = load(file)
        for tag in tags:
            for scene in range(size):
                rows = [r for r in data if r["versions"] == tag and int(r["pattern"]) == scene]
                assert len(rows) == (16 if size == 10 else 20)
                paired(f"{file} {tag} {scene}", rows, "old_us", "new_us")
    data = load("fx-first-history")
    for tag, series in (("compact", "isolated-start"), ("reserve", "isolated-start"),
                        ("bounded", "isolated-h2")):
        for live in ("94", "723", "3585", "9215"):
            pairs = {}
            for row in data:
                if row["series"] == series and row["live"] == live:
                    pairs.setdefault((row["seed"], row["round"]), {})[row["build"]] = row["begin_us"]
            assert len(pairs) == 48
            paired(f"isolated {tag} {live}", pairs.values(), "prefix", tag)
    frames = load("fx-ppm")
    assert len(frames) == 53 and all(r["identical"] == "1" for r in frames)
    print("Software frames", sum(r["file"].endswith(".ppm") for r in frames))


def compare_counts(rows, old_file, columns):
    with (HERE/old_file).open(encoding="utf-8") as stream:
        old = list(csv.DictReader(stream))
    assert len(rows) == len(old)
    for row, prior in zip(rows, old):
        for col in columns:
            assert row[col] == prior[col], (col, row[col], prior[col])


def limits(rows, keys, reducer):
    return {key: reducer(int(r[key]) for r in rows) for key in keys.split()}


def memory(rows):
    values = [int(r["rss_kib"]) for r in rows]
    tail = values[len(values)//2:]
    print("RSS KiB first/peak/last", values[0], max(values), values[-1],
          "second half min/max", min(tail), max(tail))


def runtime():
    rows = load("runtime-cpu")
    assert len(rows) == 30 and int(rows[-1]["tick"]) == 45000
    compare_counts(rows, "round7-runtime-cpu.csv", "tick routes successful packets resets".split())
    print("Runtime", [rows[-1][k] for k in "tick elapsed_s routes successful packets resets".split()])
    print("Totals", limits(rows, "over_50ms cpu_over_50ms both_over_50ms", sum))
    print("Maxima", limits(rows, "p99_us max_us cpu_p99_us cpu_max_us", max))
    worst = max(rows, key=lambda r: int(r["max_us"]))
    print("Worst wall tick / CPU", worst["worst_wall_tick"], worst["cpu_at_worst_wall_us"])
    memory(rows)


def timeline():
    rows = load("timeline")
    sums = load("windows")
    assert len(rows) == 3125 and [int(r["tick"]) for r in rows] == list(range(1, 3126))
    assert [int(r["tick"]) for r in sums] == [1500, 3000, 3125]
    for i, report in enumerate(sums):
        batch = rows[1500*i:1500*(i+1)]
        for label, key in [("", "wall_us"), ("cpu_", "cpu_us")]:
            times = sorted(int(r[key]) for r in batch)
            for n in ([99] if label else [50, 95, 99]):
                assert int(report[f"{label}p{n}_us"]) == times[((len(times)-1)*n)//100]
            assert int(report[label+"max_us"]) == times[-1]
            assert int(report[label+"over_50ms"]) == sum(t > 50000 for t in times)
        assert int(report["both_over_50ms"]) == sum(
            min(int(r["wall_us"]), int(r["cpu_us"])) > 50000 for r in batch)
        peak = max(batch, key=lambda r: int(r["wall_us"]))
        assert peak["tick"] == report["worst_wall_tick"] and peak["cpu_us"] == report["cpu_at_worst_wall_us"]
    targets = [int(r["tick"]) for r in rows if max(int(r["wall_us"]), int(r["cpu_us"])) > 50000]
    retries = load("timeline-repeat")
    assert [(int(r["tick"]), int(r["attempt"])) for r in retries] == [
        (t, i) for t in targets for i in range(9)]
    print("Slow ticks from 125 s timeline", targets)
    for key in ("cpu_ns", "wall_ns"):
        distribution("timeline repeat "+key[:-3], [int(r[key])/1000 for r in retries])


def combat(event, count):
    rows = load(event)
    done = 0
    for r in rows:
        done += int(r["window"])
        assert r["event"] == event and done == int(r["samples"])
    assert done == count
    print(event, done, rows[-1]["elapsed_s"])
    print("Totals", limits(rows, "over_40ms over_50ms cpu_over_40ms", sum))
    print("Maxima", limits(rows, "p99_us max_us cpu_p99_us cpu_max_us", max))
    memory(rows)


def final_cold():
    rows = load("fx-reload")
    assert len(rows) == 336
    for shape in ("ring", "scatter"):
        for ids in ("1", "2", "3", "456", "4", "5", "6"):
            matches = [r for r in rows if r["distribution"] == shape and r["profile"] in ids]
            assert len(matches) == len({(r["pair"], r["profile"]) for r in matches}) == 24*len(ids)
            assert sum(int(r["flipped"]) for r in matches) == len(matches)//2
            for phase in (("end",) if ids == "456" else ("begin",) if ids in "456" else ("end", "begin")):
                keys = [p+phase+"_"+k for p in ("old_", "") for k in ("calls", "bytes")]
                paired(f"{shape} {ids} {phase}", matches, "old_"+phase+"_us", phase+"_us")
                print("calls/bytes", *(median(int(r[k]) for r in matches) for k in keys))
    for r in rows:
        for k in ("end_calls", "begin_calls", "end_bytes", "begin_bytes"):
            assert int(r[k]) <= int(r["old_"+k])


def layers():
    rows = load("fx-layers")
    builds = ("base", "prefix", "compact", "bounded")
    pairs = {}
    for r in rows:
        key = tuple(int(r[k]) for k in ("seed", "round", "stage"))
        group = pairs.setdefault(key, {})
        assert r["build"] not in group
        group[r["build"]] = r
    assert len(pairs) == 8*6*12
    for (seed, run, stage), group in pairs.items():
        assert 98421 <= seed <= 98428 and 0 <= run < 6 and 0 <= stage < 12
        assert set(group) == set(builds)
        for k in ("live", "current_bytes", "history_bytes"):
            assert len({r[k] for r in group.values()}) == 1
        for k in ("end_count", "end_bytes", "begin_count", "begin_bytes"):
            assert int(group["bounded"][k]) <= int(group["base"][k])
    for build in builds:
        subset = [r for r in rows if r["build"] == build]
        print("Layers", build, limits(subset, "current_bytes history_bytes rss_kib peak_kib", max))
        print("Totals", limits(subset, "begin_count begin_bytes end_count end_bytes end_minor_faults", sum))
        for key in ("rss_kib", "peak_kib"):
            peaks = [max(int(r[key]) for r in subset if int(r["seed"]) == n) for n in range(98421, 98429)]
            print("Process peaks", key, min(peaks), median(peaks), max(peaks))
        print("Capture allocations", sum(int(r["begin_count"])+int(r["end_count"]) for r in subset),
              "bytes", sum(int(r["begin_bytes"])+int(r["end_bytes"]) for r in subset))
        print("RSS at end of each round", *(median(int(r["rss_kib"]) for r in subset
              if int(r["round"]) == n and r["stage"] == "11") for n in range(6)))


def reset_cost():
    rows = load("fx-reset")
    assert len(rows) == 96
    baseline = {}
    for r in load("fx-layers"):
        key = r["build"], r["seed"], r["round"]
        baseline.setdefault(key, []).append(r)
    groups = {}
    for row in rows:
        version, seed, n = row["build"], row["seed"], row["round"]
        layers = baseline[version, seed, n]
        assert len(layers) == 12
        for field in ("count", "bytes"):
            expected = sum(int(r["begin_"+field])+int(r["end_"+field]) for r in layers)
            assert int(row["capture_"+field]) == expected
        retained = sum(int(layers[-1][k]) for k in ("current_bytes", "history_bytes"))
        assert int(row["retained_bytes"]) == retained
        group = groups.setdefault((seed, n), {})
        for phase in ("capture", "reset"):
            group[version+phase] = float(row[phase+"_us"])
        group[version+"total"] = group[version+"capture"]+group[version+"reset"]
    assert len(groups) == 48
    for phase in ("capture", "reset", "total"):
        paired("Isolated "+phase, groups.values(), "base"+phase, "bounded"+phase)
    for case in ("burst", "ramp"):
        for source in ("layers", "reset"):
            samples = []
            for (seed, n), group in groups.items():
                if (int(n)%3 == 0) != (case == "burst"):
                    continue
                def cost(build):
                    if source == "reset":
                        return group[build+"capture"]
                    return sum(float(r["begin_us"])+float(r["end_us"]) for r in baseline[build, seed, n])
                samples.append({"before": cost("base"), "after": cost("bounded")})
            assert len(samples) == (16 if case == "burst" else 32)
            paired(f"{source} {case}", samples, "before", "after")
            total = sum(r["after"] for r in samples)/sum(r["before"] for r in samples)-1
            print("Ratio of sums", f"{total:+.2%}")
    for build in ("base", "bounded"):
        data = [r for r in rows if r["build"] == build]
        distribution(build+" reset", [float(r["reset_us"]) for r in data])
        print("Capture/Reset total us", *(sum(float(r[k]) for r in data) for k in ("capture_us", "reset_us")))
        print("RSS KiB before/after", *(median(int(r[k]) for r in data) for k in ("rss_before_kib", "rss_after_kib")))


def warm_confirmation():
    rows = load("fx-confirm")
    assert len(rows) == 960
    for tag in ("base:base", "base:bounded"):
        for pattern in range(10):
            group = [r for r in rows if r["versions"] == tag and int(r["pattern"]) == pattern]
            assert len(group) == 48 and {int(r["seed"]) for r in group} == set(range(98101, 98149))
            assert all(r["layout"] == "ABBA"[(int(r["seed"])-98101)%4] for r in group)
            paired(f"confirm {tag} {pattern}", group, "old_us", "new_us")
            if pattern in (4, 5):
                for layout in "AB":
                    sub = [r for r in group if r["layout"] == layout]
                    paired(f"  layout {layout}", sub, "old_us", "new_us")


def distribution(key, times):
    times = sorted(times)
    p99 = times[math.ceil(len(times)*0.99)-1]
    print(f"{key} us median/p99/max {median(times):.2f} {p99:.2f} {max(times):.2f}",
          "over 40/50 ms", sum(t > 40000 for t in times), sum(t > 50000 for t in times))


def soak(rows, clock, total):
    assert all(float(a["elapsed_s"]) < float(b["elapsed_s"]) for a, b in zip(rows, rows[1:]))
    print("Seconds elapsed/CPU", rows[-1]["elapsed_s"], rows[-1][total])
    memory(rows)
    for key in (clock, "wall_us"):
        distribution(key, [float(r[key]) for r in rows])
    print("Both over 50 ms", sum(min(float(r[clock]), float(r["wall_us"])) > 50000 for r in rows))
    worst = max(rows, key=lambda r: float(r["wall_us"]))
    print("Worst wall step / CPU", worst["step"], worst[clock])


def long_replays():
    rows = load("actor-soak")
    assert len(rows) == 5166
    assert all(int(r["step"]) == i and int(r["profile"]) == i//41%6 for i, r in enumerate(rows))
    print("Actor")
    soak(rows, "tick_us", "cpu_s")
    print("After a full cycle")
    memory(rows[246:])
    for i in range(6):
        distribution(f"actor {i}", [float(r["tick_us"]) for r in rows if int(r["profile"]) == i])
    rows = load("fx-soak")
    assert len(rows) == 3001 and all(int(r["step"]) == i+1 for i, r in enumerate(rows))
    keys = [phase+"_"+k for phase in ("begin", "end", "apply", "reset") for k in ("calls", "bytes")]
    print("FX")
    soak(rows, "cpu_us", "process_cpu_s")
    print("After a full cycle")
    memory(rows[500:])
    print("FX CPU delta s", float(rows[-1]["process_cpu_s"])-float(rows[0]["process_cpu_s"]))
    print("500-step RSS peaks", *(max(int(r["rss_kib"]) for r in rows[i:i+500]) for i in range(0, 3000, 500)))
    for high in (False, True):
        live = [int(r["occupied"]) for r in rows if (int(r["occupied"]) >= 8000) == high]
        print("FX occupation", len(live), min(live), max(live))
    compare_counts(rows, "round7-fx-soak.csv", ["step", "occupied", *["old_"+k for k in keys]])
    for r in rows:
        for k in keys:
            assert int(r[k]) <= int(r["old_"+k])
    for prefix in ("old_", ""):
        print(prefix or "release")
        for phase in ("begin", "end", "reset", "apply"):
            keys = [prefix+phase+"_"+k for k in ("us", "calls", "bytes")]
            print(phase, "us/calls/bytes", *(int(sum(float(r[k]) for r in rows)) for k in keys))
        times = [sum(float(r[prefix+k+"_us"]) for k in ("begin", "end")) for r in rows]
        distribution("capture", times)
        print("capture total us", int(sum(times)))
        calls = [int(r[prefix+"begin_calls"])+int(r[prefix+"end_calls"]) for r in rows]
        slow = [n for n, t in enumerate(times) if t > 50000]
        print("with allocations among slow captures", sum(calls[n] > 0 for n in slow), "of", len(slow))
        print("capture allocations", sum(calls), "bytes",
              sum(int(r[prefix+"begin_bytes"])+int(r[prefix+"end_bytes"]) for r in rows))
        distribution("apply", [float(r[prefix+"apply_us"]) for r in rows])


def revisit():
    rows = load("revisit")
    targets = {int(r["worst_wall_tick"]) for r in load("runtime-cpu")}
    assert len(targets) == 30
    expected = sorted(targets | {1, 101, 501})
    assert [(int(r["tick"]), int(r["attempt"])) for r in rows] == [
        (tick, attempt) for tick in expected for attempt in range(9)]
    assert all(int(r["cpu_ns"]) >= sum(int(r[k]) for k in ("reference_ns", "current_ns", "packets_ns", "cape_ns"))
               for r in rows)
    for tick in expected:
        group = [r for r in rows if int(r["tick"]) == tick]
        assert len({(r["routes"], r["packets"]) for r in group}) == 1
        if tick in (1, 101, 501, 9113, 17875, 19287):
            print("Tick", tick, "routes/packets", group[0]["routes"], group[0]["packets"])
            for key in ("cpu_ns", "reference_ns", "current_ns", "packets_ns", "cape_ns"):
                times = [int(r[key])/1000 for r in group]
                print(key, "median/max us", median(times), max(times))
    for key in ("cpu_ns", "wall_ns"):
        distribution("revisit "+key[:-3], [int(r[key])/1000 for r in rows if int(r["tick"]) in targets])


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run with assertions enabled")
    actors()
    reloads()
    final_cold()
    layers()
    reset_cost()
    warm_confirmation()
    long_replays()
    runtime()
    revisit()
    timeline()
    combat("duel", 6145)
    combat("revival", 12300)
