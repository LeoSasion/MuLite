#!/usr/bin/env python3
"""Exercise exact-once transform callbacks with delayed helper startup."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("--sanitize", action="store_true")
    parser.add_argument("--rounds", type=int, default=96)
    parser.add_argument("--interval-ms", type=int, default=80)
    parser.add_argument("--delayed", action="store_true",
                        help="require the caller to handle ranges of delayed workers")
    args = parser.parse_args()
    if not 1 <= args.rounds <= 10000 or not 1 <= args.interval_ms <= 10000:
        parser.error("expected rounds and interval in 1..10000")
    header = (args.game/"client/src/render/TransformWorkers.h").read_text()
    # Control helper availability only at thread creation. Use the real
    # mutex, condition variables, job publication and completion paths.
    for old, new in (("std::thread::hardware_concurrency()", "Gate::cores"),
                     ("Worker(id);", "Gate::start(id); Worker(id);")):
        if header.count(old) != 1:
            raise ValueError(f"update worker fixture for {old}")
        header = header.replace(old, new)
    with tempfile.TemporaryDirectory() as path:
        tmp = Path(path)
        (tmp/"team.h").write_text(header)
        flags = ["-std=c++17", "-pthread", "-UNDEBUG", "-no-pie"]
        if args.sanitize:
            flags += ["-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"]
        else:
            flags += ["-O3"]
        subprocess.run([os.environ.get("CXX", "c++"), *flags, "-I", tmp,
                        HERE/"transform_workers.cpp", "-o", tmp/"test"], check=True)
        subprocess.run([tmp/"test", str(args.rounds), str(args.interval_ms),
                        str(int(args.delayed))], check=True,
                       timeout=60+16*args.interval_ms/1000+args.rounds/10)


if __name__ == "__main__":
    main()
