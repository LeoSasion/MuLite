#!/usr/bin/env python3
from pathlib import Path
import subprocess
import sys
import tomllib

from install import ROOT, plan, verify

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from check_items import verify_items


def main():
    verify(*plan())
    verify_items(ROOT)

    subprocess.run([sys.executable, "client/tools/mulite_maps.py"], check=True)
    subprocess.run([sys.executable, "server/tools/check-npcs.py"], check=True)
    maps = Path("server/MuServer/Data/Maps")
    if {p.parent.name for p in maps.glob("*/Map.toml")} != {"04-LostTower"}:
        raise ValueError("服务端地图目录异常")
    settings = tomllib.loads((maps / "04-LostTower/Map.toml").read_text("utf8"))
    if settings["dead_gate"] != 42:
        raise ValueError("复活门异常")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.CalledProcessError) as exc:
        sys.exit(str(exc))
