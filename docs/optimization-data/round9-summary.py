#!/usr/bin/env python3
"""Recheck round 9 archived CPU measurements. No game install or GPU required."""
from collections import Counter, defaultdict
import csv
from pathlib import Path
from statistics import median

ROOT = Path(__file__).resolve().parent


def read(name, count=None):
    with (ROOT / f"round9-{name}.csv").open(encoding="utf-8") as f:
        data = list(csv.DictReader(f))
    assert data and (count is None or len(data) == count), (name, count, len(data))
    assert all(None not in r and None not in r.values() for r in data)
    return data


def prior(name):
    with (ROOT / f"round8-{name}.csv").open(encoding="utf-8") as f:
        return list(csv.DictReader(f))


def groups(rows, *keys):
    table = defaultdict(list)
    for row in rows:
        table[tuple(row[k] for k in keys)].append(row)
    return table


def change(pairs):
    return median((b/a - 1)*100 for a, b in pairs)


def compare(title, pairs):
    pairs = list(pairs)
    a, b = zip(*pairs)
    print(f"{title:34} {len(pairs):4} {median(a):11.2f} -> {median(b):11.2f}"
          f" {change(pairs):+7.2f}%  lower {sum(b_value < a_value for a_value, b_value in pairs)}")


def poses():
    models = read("bones", 318)
    counts = Counter(int(v["runs"]) for v in models)
    assert max(counts) == 8
    assert all(0 <= int(v["singletons"]) <= int(v["runs"]) <= int(v["active"]) <= int(v["bones"])
               for v in models)
    print("Models by run count", sorted(counts.items()))
    for (phase, live), data in groups(read("pose", 1264), "phase", "live").items():
        samples = groups(data, "seed")
        assert len(samples) == (40 if phase == "read" else 28)
        for tag in ("control", "compact") if phase != "experiment" else ("control", "runs", "spans"):
            paired = []
            for batch in samples.values():
                values = {v["build"]: float(v["us"]) for v in batch}
                assert len(values) == len(batch)
                paired.append((values["base"], values[tag]))
            compare(f"{phase} {live} {tag} us", paired)
    # A row in the archive contains within-seed medians at the same load.
    print("Paired CPU changes (%) in preparation / read / total")
    for (test, live, control), data in groups(read("batch", 4336), "test", "live", "control").items():
        size = 8 if test.startswith(("fresh-", "verify-")) and control != "0" else 16
        assert all(int(v["samples"]) == size for v in data)
        assert len(data) == (32 if test.startswith("verify-") else 36 if test.startswith("fresh-") else 64)
        deltas = [change((float(v[f"before_{p}_ns"]), float(v[f"after_{p}_ns"])) for v in data)
                  for p in ("prep", "read", "total")]
        print(test, live, control, *(f"{x:+.2f}" for x in deltas))
    samples = groups(read("isolated", 5952), "seed", "build")
    totals = defaultdict(dict)
    for (seed, build), rows in samples.items():
        assert [int(v["tick"]) for v in rows] == list(range(31))
        totals[seed][build] = median(int(v["cpu_ns"]) for v in rows)
    assert len(totals) == 48
    for old, new in [("base", "control"), ("base", "compact"), ("base", "both"), ("compact", "both")]:
        compare(f"isolated {old}/{new} ns", ((v[old], v[new]) for v in totals.values()))
    for (tag, case), data in groups(read("solo", 4800), "tag", "case").items():
        batches = groups(data, "seed")
        assert len(batches) == 32 and all(len(g) == 6 for g in batches.values())
        compare(f"track {tag} {case} ns", ((median(float(v["before_ns"]) for v in g),
                                           median(float(v["after_ns"]) for v in g))
                                          for g in batches.values()))


def process_pairs():
    records = read("individual", 3456)
    series = groups(records, "seed", "live", "build")
    assert len(series) == 36*2*3
    for (seed, live, build), g in series.items():
        assert 440 <= int(seed) <= 475 and live in {"100", "400"}
        assert all(v["link"] == "ABBA"[int(seed) % 4] for v in g)
        assert [int(v["tick"]) for v in g] == list(range(16))
        assert all(0 < int(v["prep_ns"]) + int(v["read_ns"]) <= int(v["total_ns"]) for v in g)
    for (live,), rows in groups(records, "live").items():
        for build in ("before", "current", "control"):
            builds = [v for v in rows if v["build"] == build]
            assert Counter(v["position"] for v in builds) == {"0": 192, "1": 192, "2": 192}
        for metric in ("prep_ns", "read_ns", "total_ns"):
            def per_seed(seed, build):
                return median(int(v[metric]) for v in series[str(seed), live, build])
            for tag in ("current", "control"):
                compare(f"process {live} {tag} {metric}",
                        ((per_seed(i, "before"), per_seed(i, tag)) for i in range(440, 476)))


def reuse():
    # Probe-only misses are deliberately excluded from the allocation path.
    for file, rows, scenario, action in [
            ("spawn", 6912, "reused", "spawn_ns"), ("retire", 9216, "order", "forget_ns")]:
        for (live, kind), data in groups(read(file, rows), "live", scenario).items():
            samples = groups(data, "seed", "burst") if file == "spawn" else groups(data, "seed")
            assert len(samples) == (64 if file == "spawn" else 32)
            pairs = defaultdict(list)
            for batch in samples.values():
                by_build = groups(batch, "build")
                assert all(len(x) == 6 for x in by_build.values())
                for col in [action, "total", "capture_ns", "restore_ns", "probe_ns"]:
                    if col == "probe_ns" and (file != "spawn" or kind == "1"):
                        continue
                    times = {name: median(int(v[col]) if col != "total" else
                                          int(v["capture_ns"])+int(v[action])+int(v["restore_ns"])
                                          for v in g) for (name,), g in by_build.items()}
                    for build in ("current", "control"):
                        pairs[build, col].append((times["before"], times[build]))
            for (build, col), values in pairs.items():
                compare(f"{file} {live} {kind} {build} {col}", values)


def cost_total(row):
    return int(row["begin_us"]) + int(row["end_us"])


def growth():
    metadata = {r["build"]: r for r in read("metadata", 4)}
    for name, row in metadata.items():
        print("startup", name, row["heap_calls"], int(row["pool_bytes"])+int(row["heap_bytes"]))
    for (test, shape), data in groups(read("growth", 1512), "test", "shape").items():
        reference = "base" if test == "confirm" else "key"
        candidate = {"confirm": "tier", "storage": "ship", "mapped": "map16"}[test]
        for burst in (False, True):
            part = [v for v in data if (int(v["round"]) % 3 == 0) == burst]
            series = groups(part, "seed", "round")
            assert len(series) == (14 if test == "storage" else 12) * (2 if burst else 4)
            pairs = defaultdict(list)
            for batch in series.values():
                lookup = {v["build"]: v for v in batch}
                assert len(lookup) == len(batch)
                for key in ("us", "bytes", "count", "minor_faults", "peak_rss_kib"):
                    def cost(tag):
                        row = lookup[tag]
                        if key == "peak_rss_kib":
                            return int(row[key])
                        return int(row["begin_"+key])+int(row["end_"+key])
                    pairs[key].append((cost(reference), cost(candidate)))
                if test == "mapped":
                    pairs["us vs R8"].append((cost_total(lookup["base"]), cost_total(lookup[candidate])))
            for key, values in pairs.items():
                compare(f"{test} {shape} {'burst' if burst else 'ramp'} {key}", values)
    for (shape,), data in groups(read("reload", 432), "shape").items():
        for burst in (False, True):
            series = groups([v for v in data if (int(v["round"]) % 3 == 0) == burst], "seed", "round")
            pairs = defaultdict(list)
            for g in series.values():
                by_build = {v["build"]: v for v in g}
                assert all(int(v["retained_bytes"]) == 12625120 for v in g)
                for key in ("capture_us", "reset_us", "total_us"):
                    def cost(tag):
                        row = by_build[tag]
                        if key == "total_us":
                            return float(row["capture_us"])+float(row["reset_us"])
                        return float(row[key])
                    pairs[key].append((cost("key"), cost("map16")))
            for key, values in pairs.items():
                compare(f"reload {shape} {'burst' if burst else 'ramp'} {key}", values)


def ring_reload():
    all_runs = [("reload", read("reload", 432)), ("ring-check", read("ring-check", 384))]
    for name, data in all_runs:
        subset = [v for v in data if v["shape"] == "ring"]
        versions = {"base", "key", "map16"}
        if name == "ring-check":
            versions.add("control")
            for (seed,), g in groups(subset, "seed").items():
                assert 128303 <= int(seed) <= 128318
                labels = ["base", "key", "control", "map16"]
                layout = [labels[(int(seed)-128303+j) % 4] for j in (0, 1, 3, 2)]
                assert all(v["build"] == layout[int(v["pos"])] for v in g)
        for scenario, rounds in (("first", [0]), ("later", [3]), ("burst", [0, 3]), ("ramp", [1, 2, 4, 5])):
            pairs = defaultdict(list)
            selected = [v for v in subset if int(v["round"]) in rounds]
            for g in groups(selected, "seed", "round").values():
                assert len(g) == len(versions) and {v["build"] for v in g} == versions
                assert all(int(v["retained_bytes"]) == 12625120 for v in g)
                values = {v["build"]: float(v["capture_us"])+float(v["reset_us"]) for v in g}
                for a, b in [("key", "map16"), ("base", "map16"), ("key", "control")]:
                    if b in values:
                        pairs[a,b].append((values[a], values[b]))
            for (old, new), v in pairs.items():
                assert len(v) == (16 if name == "ring-check" else 12)*len(rounds)
                compare(f"{name} {scenario} {old}/{new} us", v)


def steady():
    for (test, pair, mode), data in groups(read("steady", 9296), "test", "versions", "mode").items():
        ratios = {}
        for (pattern,), g in groups(data, "pattern").items():
            assert len(g) == {"identities":16, "pages-vs-key":12, "mfinal":24, "final":32}[test]
            ratios[int(pattern)] = change((float(v["old_us"]), float(v["new_us"])) for v in g)
        for first, stop in ([(0,10)] if mode == "warm" else [(1,10), (11,20)]):
            changes = [ratios[i] for i in range(first, stop)]
            print(test, pair, mode, first, f"median {median(changes):+.2f}",
                  *(f"{x:+.2f}" for x in changes))


def verify_pose_windows(frames, windows):
    start = 0
    for w in windows:
        end = int(w["tick"])
        span = frames[start:end]
        assert end > start and len(span) == end-start
        assert [int(v["tick"]) for v in span] == list(range(start+1, end+1))
        assert all(int(x) >= 0 for v in span for x in v.values())
        assert int(w["poses"]) == end*400 and int(w["serial_checks"]) == end*2
        wall = sorted(int(v["wall_ns"]) for v in span)
        assert int(w["over_50ms"]) == sum(t > 50_000_000 for t in wall)
        for pct, key in [(50, "p50_us"), (95, "p95_us"), (99, "p99_us"), (100, "max_us")]:
            rank = (len(span)*pct+99)//100 - 1
            assert abs(float(w[key])*1000 - wall[rank]) <= 51
        start = end
    assert start == len(frames)


def pose_timeline():
    frames = read("pose-timeline", 3600)
    windows = read("pose-replay", 30)
    verify_pose_windows(frames, windows)
    assert all(int(w["tick"]) == i*120 for i,w in enumerate(windows, 1))
    print("pose replay elapsed, first/peak/final RSS", windows[-1]["elapsed_s"], windows[0]["rss_kib"],
          max(int(v["rss_kib"]) for v in windows), windows[-1]["rss_kib"])
    for metric in ("wall_ns", "cpu_ns", "start_delay_ns"):
        values = sorted(int(v[metric]) for v in frames)
        print(metric, "p50 p99 max slow", median(values), values[3563], values[-1],
              sum(t > 50_000_000 for t in values))
    for metric in ("minflt", "majflt", "nvcsw", "nivcsw"):
        print(metric, "slow wall ticks with event", sum(int(v[metric]) > 0 for v in frames
                                                       if int(v["wall_ns"]) > 50_000_000))
    print("pose worst wall", max(frames, key=lambda v: int(v["wall_ns"])))


def soaks():
    previous = prior("fx-soak")
    assert len(previous) == 3001
    for variant in ("ship", "map"):
        data = read(variant+"-soak", 3001)
        for i, (old, new) in enumerate(zip(previous, data), 1):
            assert new["step"] == old["step"] == str(i)
            assert old["occupied"] == new["occupied"]
            for phase in ("begin", "end", "apply", "reset"):
                for metric in ("calls", "bytes"):
                    key = phase+"_"+metric
                    assert old[key] == new["old_"+key]
        print(variant, "elapsed", data[-1]["elapsed_s"], "max RSS", max(int(r["rss_kib"]) for r in data),
              "final RSS", data[-1]["rss_kib"])
        for metric in ("calls", "bytes"):
            for prefix in ("old_", ""):
                print(prefix+metric, sum(int(r[prefix+phase+"_"+metric]) for r in data
                                        for phase in ("begin", "end")))
        for col in ("wall_us", "cpu_us"):
            values = sorted(float(r[col]) for r in data)
            print(col, "p50 p99 max slow", median(values), values[2970], values[-1],
                  sum(x > 50000 for x in values))
    poses = read("pose-soak", 60)
    assert all(int(v["tick"]) == i*60 and int(v["poses"]) == i*24000 and
               int(v["serial_checks"]) == i*120 for i, v in enumerate(poses, 1))
    for event, n in (("duel", 6145), ("revival", 12300), ("pose", 3600)):
        data = poses if event == "pose" else read(event)
        if event != "pose":
            assert sum(int(v["window"]) for v in data) == int(data[-1]["samples"]) == n
            print(event, "max process CPU", max(int(v["cpu_max_us"]) for v in data))
        print(event, data[-1]["elapsed_s"], "max us", max(float(v["max_us"]) for v in data),
              "slow", sum(int(v["over_50ms"]) for v in data),
              "first/peak/final RSS", data[0]["rss_kib"], max(int(v["rss_kib"]) for v in data),
              data[-1]["rss_kib"])


def runtime():
    counts = ("tick", "routes", "successful", "packets", "resets")
    old = prior("runtime-cpu")
    assert len(old) == 30
    for name in ("plain", "usage"):
        windows = read("runtime-"+name, 60)
        long_ticks = read("slow-"+name)
        assert all(a[k] == b[k] for a,b in zip(old, windows) for k in counts)
        assert int(windows[-1]["tick"]) == 90000
        for i, w in enumerate(windows):
            part = [v for v in long_ticks if (int(v["tick"])-1)//1500 == i]
            assert int(w["over_50ms"]) == sum(int(v["wall_us"])>50000 for v in part)
            assert int(w["cpu_over_50ms"]) == sum(int(v["cpu_us"])>50000 for v in part)
            assert int(w["both_over_50ms"]) == sum(min(int(v["cpu_us"]),int(v["wall_us"]))>50000 for v in part)
            if int(w["max_us"]) > 50000:
                worst = max(part, key=lambda v:int(v["wall_us"]))
                assert worst["tick"] == w["worst_wall_tick"]
                assert worst["wall_us"] == w["max_us"] and worst["cpu_us"] == w["cpu_at_worst_wall_us"]
        print(name, *(windows[-1][k] for k in counts))
        print("wall / CPU / both slow", *(sum(int(v[k]) for v in windows) for k in
                                         ("over_50ms","cpu_over_50ms","both_over_50ms")))
        print("wall / CPU max", *(max(int(v[k]) for v in windows) for k in ("max_us","cpu_max_us")))
        print("first/peak/final RSS", windows[0]["rss_kib"], max(int(v["rss_kib"]) for v in windows),
              windows[-1]["rss_kib"])
        if name == "usage":
            for key in ("minflt", "majflt", "nvcsw", "nivcsw"):
                print(key, "slow ticks with event", sum(int(v[key])>0 for v in long_ticks),
                      "all ticks event count", sum(int(v[key]) for v in windows))
            print("late starts >40ms", sum(int(v["delayed_40ms"]) for v in windows),
                  "largest delay", max(int(v["max_delay_us"]) for v in windows))
        old = windows
    revisits = read("revisit", 198)
    for batch in groups(revisits, "tick").values():
        assert [int(r["attempt"]) for r in batch] == list(range(9))
        assert len({(r["routes"],r["packets"]) for r in batch}) == 1
    print("revisit max wall/cpu ns", *(max(int(v[k]) for v in revisits) for k in ("wall_ns","cpu_ns")))

    trials = read("revisit-usage", 261)
    selected = {v["tick"] for v in long_ticks if int(v["tick"]) <= 84000}
    assert len(selected) == 29 and {v["tick"] for v in trials} == selected
    for batch in groups(trials, "tick").values():
        assert [int(v["attempt"]) for v in batch] == list(range(9))
        assert len({(v["routes"], v["packets"]) for v in batch}) == 1
        for v in batch:
            assert sum(int(v[key]) for key in ("reference_ns", "current_ns", "packets_ns", "cape_ns")) <= int(v["cpu_ns"])
    for metric in ("wall_ns", "cpu_ns", "reference_ns", "current_ns", "packets_ns", "cape_ns"):
        values = [int(v[metric]) for v in trials]
        print("usage retries", metric, "median/max", median(values), max(values),
              "slow", sum(x > 50_000_000 for x in values))
    print("common slow inputs", len({v["tick"] for v in read("slow-plain")} &
                                    {v["tick"] for v in long_ticks}))


    repeated = read("revisit-all", 747)
    marked = read("slow-plain") + long_ticks
    observed = {v["tick"] for v in marked}
    assert len(observed) == len(marked) == 83 and {v["tick"] for v in repeated} == observed
    assert sum(int(v["cpu_us"]) > 50000 for v in marked) == 16
    for data in (trials, repeated, revisits):
        for batch in groups(data, "tick").values():
            assert [int(v["attempt"]) for v in batch] == list(range(9))
    for batch in groups(trials + repeated + revisits, "tick").values():
        assert len({(r["routes"], r["packets"]) for r in batch}) == 1
    for v in repeated:
        assert sum(int(v[k]) for k in ("reference_ns", "current_ns", "packets_ns", "cape_ns")) <= int(v["cpu_ns"])
    for metric in ("wall_ns", "cpu_ns", "reference_ns", "current_ns", "packets_ns", "cape_ns"):
        values = [int(v[metric]) for v in repeated]
        print("all retries", metric, "median/max", median(values), max(values),
              "slow", sum(x > 50_000_000 for x in values))


if __name__ == "__main__":
    poses()
    process_pairs()
    reuse()
    growth()
    steady()
    ring_reload()
    soaks()
    pose_timeline()
    runtime()
    images = read("ppm", 53)
    assert [r["file"] for r in images] == [f"frame{n:03}.ppm" for n in range(52)] + ["fx.trace"]
    assert all(r["matches"] == "current+key+ship+map16" and len(r["sha256"]) == 64 for r in images)
    assert int(images[-1]["bytes"]) == 4679148
    print("PASS round 9 CPU archive")
