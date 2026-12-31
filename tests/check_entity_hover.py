#!/usr/bin/env python3
"""Compare picking, 400 character slots, party links and SAT with V8.9.0."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

from check_visual_suite import restore

MOUSE = "platform/input/Mouse_Hover.cpp"
GEOMETRY = "game/math/Geometry.cpp"
RENAME = (
    "Map_InitRayCast", "RenderTerrainTile", "Entity_SelectNearest", "ItemOnGround_HoverTest",
    "Party_HPBar_HoverCheck", "Mouse_UpdateHoverTargets", "TurnAngle2", "Vec3_Cross",
    "Angle_Clamp", "CreateAngle", "Vec3_Normalize", "Terrain_QuadEqual", "Collision_SegmentToOBB",
    "Collision_ObbAxisOverlap", "Collision_PointInPolygon", "VectorMA", "Math_Fmax", "Math_Fmin",
)


def replay(args, work):
    game = args.game.resolve()
    original = restore(game, work, args.release) / "client/src"
    src = game / "client/src"
    flags = (["-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=all"]
             if args.sanitize else ["-O3"])
    cxx = [os.environ.get("CXX", "c++"), "-std=c++17", *flags, "-ffp-contract=off",
           "-fno-strict-aliasing", "-ffunction-sections", "-fdata-sections", "-I", src]
    # Only rename the reference symbols. Both pickers call the same party functions
    # and see the same pool, camera and hero pointers.
    rename = [f"-D{name}=Before_{name}" for name in RENAME]
    old_mouse = src if args.only == "geometry" else original
    old_geometry = src if args.only == "scan" else original
    for unit, obj in ((old_mouse/MOUSE, "old-mouse.o"), (old_geometry/GEOMETRY, "old-geometry.o")):
        subprocess.run([*cxx, *rename, "-c", unit, "-o", obj], check=True, cwd=work)
    case = Path(__file__).resolve().with_name("entity_hover.cpp")
    subprocess.run([*cxx, case, "old-mouse.o", "old-geometry.o", src/MOUSE, src/GEOMETRY,
                    src/"game/party/Party_NameMatch.cpp", src/"game/entity/EntityName.cpp",
                    "-Wl,--gc-sections", "-o", "hover"], check=True, cwd=work)
    subprocess.run(["./hover", *(["--bench"] if args.bench else [])], check=True, cwd=work)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, help="prepared Mu-Linux tree")
    parser.add_argument("--release", type=Path, help="c3f370e release/ directory for shallow clones")
    parser.add_argument("--only", choices=("scan", "geometry"), help="change only the specified unit")
    options = parser.add_mutually_exclusive_group()
    options.add_argument("--bench", action="store_true")
    options.add_argument("--sanitize", action="store_true")
    with tempfile.TemporaryDirectory() as work:
        replay(parser.parse_args(), Path(work).resolve())
