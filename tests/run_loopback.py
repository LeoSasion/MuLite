"""Launch a disposable IPv4 loopback server and summarize guest traffic."""
import math
import os
from pathlib import Path
import re
import secrets
import shutil
import signal
import socket
import subprocess
import sys
import time


def stage(game, tmp):
    root = game / "server/MuServer"
    exclude = shutil.ignore_patterns("Keys", "*.key", "*.pem")
    shutil.copytree(root / "Data", tmp / "Data", ignore=exclude)
    shutil.copytree(root / "GameServer/DATA", tmp / "GameServer/DATA", ignore=exclude)
    shutil.copyfile(game / "client/bin/Client/Content/map/04-LostTower/terrain/Floor1.mlt", tmp / "Floor1.mlt")
    # Use a throwaway machine identity. GuestKey creates the independent
    # guest credentials in peer<N>/User. No installed user profile is read.
    (tmp / "identity.txt").write_text(secrets.token_hex(16))
    (tmp / "peer1/User").mkdir(parents=True)
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as probe:
        probe.bind(("127.0.0.1", 0))
        port = probe.getsockname()[1]
    ini = tmp / "GameServer/DATA/GameServerInfo - StartUp.dat"
    data, n = re.subn(rb"(?m)^ServerPort=\d+", f"ServerPort={port}".encode(), ini.read_bytes())
    assert n == 1
    ini.write_bytes(data)
    return port


def wait_ready(tmp, server):
    deadline = time.monotonic() + 60
    while time.monotonic() < deadline:
        assert server.poll() is None, "GameServer exited during startup"
        for path in (tmp / "GameServer/LOG").glob("*.txt"):
            data = path.read_bytes()
            public = re.search(rb"[Pp]ublica: *([a-fA-F0-9]{64})", data)
            if public and b"Terrain, gate, rules and NPCs loaded" in data:
                (tmp / "public.txt").write_bytes(public.group(1))
                time.sleep(1.25)
                return
        time.sleep(0.1)
    raise RuntimeError("local server identity or terrain initialization missing")


def stop(child):
    if child is not None and child.poll() is None:
        child.terminate()
        try:
            child.wait(timeout=6)
        except subprocess.TimeoutExpired:
            child.kill()
            child.wait()


def report(tmp, mode, count, samples, seconds):
    rows = [line.split(",") for line in (tmp / "events").read_text().splitlines()]
    key = "JOIN" if mode == "login" else "ROUND"
    completed = [r for r in rows if r[0] == key]
    assert len(completed) == count
    if mode == "rejoin":
        returns = [r for r in rows if r[0] == "RETURN"]
        assert [r[1] for r in returns] == [("wounded", "dead", "alive")[i%3] for i in range(count)]
        print(f"Rejoined on a new slot {sum(r[2] != r[3] for r in returns)}/{count} times")
    assert rows[-1][:2] == ["PASS", str(count)]
    metrics = sorted(int(r[-1]) for r in completed)
    p50, p95, p99 = (metrics[math.ceil(len(metrics)*q)-1] for q in (0.5, 0.95, 0.99))
    print(f"{mode} {count} elapsed={seconds:.2f}s p50/p95/p99/max={p50}/{p95}/{p99}/{metrics[-1]}ms")
    print(f"GameServer samples={len(samples)} RSS first/mid/last/peak KiB "
          f"{samples[0]}/{samples[len(samples)//2]}/{samples[-1]}/{max(samples)}")
    if mode == "login":
        print(f"Distinct socket slots {len({r[2] for r in completed})}")
    else:
        print("Sent/cast replies/damage reports/deaths/revivals "
              f"{sum(int(r[2]) for r in completed)}/" + "/".join(rows[-1][2:6]))
        print("Positive damage reports/observed deaths/heartbeat replies/remaining mana "
              + "/".join(rows[-2][1:]))
    warnings = sum(len(path.read_bytes().splitlines()) for path in (tmp / "GameServer/LOG_HACK").glob("*.txt"))
    print(f"Server validation log lines {warnings}")
    assert not warnings
    print(f"PASS loopback {mode} x {count}")


def run(game, tmp, mode, count):
    assert mode in ("login", "battle", "rejoin") and count > 0
    port = stage(game, tmp)
    server = peer = None
    samples = []
    try:
        with (tmp / "server.log").open("wb") as out:
            server = subprocess.Popen([tmp / "server"], cwd=tmp / "GameServer",
                                      env=dict(os.environ, HOME=str(tmp), MU_DATA_PATH="../Data"),
                                      stdout=out, stderr=subprocess.STDOUT)
        wait_ready(tmp, server)
        start = time.monotonic()
        with (tmp / "events").open("wb") as out:
            peer = subprocess.Popen([tmp / "peer", str(port), str(count), mode], cwd=tmp / "peer1",
                                    env=dict(os.environ, HOME=str(tmp / "peer1"), MU_CLIENT_ROOT=""),
                                    stdout=out)
        deadline = start + 65 + count * (8 if mode == "login" else 120)
        while peer.poll() is None:
            assert server.poll() is None, "GameServer exited"
            if time.monotonic() > deadline:
                raise TimeoutError("test stalled")
            status = Path(f"/proc/{server.pid}/status").read_text()
            samples.append(int(re.search(r"VmRSS:\s+(\d+)", status)[1]))
            time.sleep(0.5)
        if peer.returncode == 77:
            print("SKIP no mage assigned by server")
            raise SystemExit(77)
        assert peer.returncode == 0 and server.poll() is None, "loopback run failed"
        report(tmp, mode, count, samples, time.monotonic()-start)
    finally:
        stop(peer)
        stop(server)


def interrupted(*_):
    raise KeyboardInterrupt


if __name__ == "__main__":
    signal.signal(signal.SIGTERM, interrupted)
    signal.signal(signal.SIGHUP, interrupted)
    run(Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3], int(sys.argv[4]))
