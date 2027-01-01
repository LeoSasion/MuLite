#!/usr/bin/env bash
# Real F3/03 handler, floor reader, world installation and grid. Decode all eight
# terrain textures. Isolate the window, GPU, model loader, props and hero spawn.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
game=$(cd "${1:-$here/../Mu-Linux}" && pwd)
src=$game/client/src
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
"${CXX:-c++}" -std=c++17 -O2 -fno-strict-aliasing -ffunction-sections -fdata-sections \
    -I"$src" "$here/world_entry.cpp" "$src/net/Recv/Recv_Character.cpp" \
    "$src/scenes/Scene_OpenWorld.cpp" "$src/game/terrain/Terrain.cpp" "$src/game/math/Math_3D.cpp" \
    "$src/game/terrain/TowerModels.cpp" "$src/render/Texture/ImageCodec.cpp" "$src/render/Texture/Texture.cpp" \
    -Wl,--gc-sections -o "$tmp/entry"
(cd "$tmp" && ./entry "$game/client/bin/Client/Content/map/04-LostTower/terrain/Floor1.mlt")
