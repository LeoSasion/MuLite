#!/usr/bin/env bash
# Uses the installed MuLite sources. No assets, window, or GameServer required.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
src=${1:-"$root/Mu-Linux/client/src"}
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
"${CXX:-c++}" -std=c++17 -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections \
    -I"$src" "$root/tests/revival.cpp" "$src/net/Recv/Recv_Character.cpp" \
    "$src/game/core/Player_InputTick.cpp" "$src/game/path/AutoWalk.cpp" "$src/game/path/PathFinder.cpp" \
    "$src/app/core/Legacy_Runtime.cpp" "$src/game/entity/Entity_Spawn.cpp" "$src/game/core/HeroVitals.cpp" -o "$tmp/revival"
"$tmp/revival"
