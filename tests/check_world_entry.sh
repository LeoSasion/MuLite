#!/usr/bin/env bash
# Real F3/03 handler, floor reader, world installation and grid. Stand-ins
# isolate the window, graphics resources, props and character spawn boundary.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
game=$(cd "${1:-$here/../Mu-Linux}" && pwd)
src=$game/client/src
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
"${CXX:-c++}" -std=c++17 -O2 -fno-strict-aliasing -ffunction-sections -fdata-sections \
    -I"$src" "$here/world_entry.cpp" "$src/net/Recv/Recv_Character.cpp" \
    "$src/scenes/Scene_OpenWorld.cpp" "$src/game/terrain/Terrain.cpp" "$src/game/math/Math_3D.cpp" \
    -Wl,--gc-sections -o "$tmp/entry"
(cd "$tmp" && ./entry "$game/client/bin/Client/Content/map/04-LostTower/terrain/Floor1.mlt")
