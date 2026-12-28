#!/usr/bin/env python3
"""Export only this version's client files."""
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "tools"))
from stage_client import main

if __name__ == "__main__":
    main(HERE / "client.json")
