#!/usr/bin/env python3
from pathlib import Path
import subprocess
import sys

from install import ROOT, plan, verify

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from check_items import verify_items


def main():
    verify(*plan())
    verify_items(ROOT)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.CalledProcessError) as exc:
        sys.exit(str(exc))
