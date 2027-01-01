#!/usr/bin/env bash
# Replay viewport traffic against the installed client and Tower 1. No server or GPU.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
game=${1:-"$root/Mu-Linux"}
src="$game/client/src"
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
cxx=${CXX:-c++}
flags=(-std=c++17 -O2 -ffunction-sections -fdata-sections -I"$src")
"$cxx" "${flags[@]}" -DNDEBUG -c "$src/game/path/PathFinder.cpp" -o "$tmp/path.o"
# Keep only the four incoming opcodes under test. Unexpected dispatch aborts.
mapfile -t stubs < <(sed -nE '/^void NetRecv_(10|11|12|14)\(/!s/^void (NetRecv_[0-9A-F]{2})\(.*/-D\1=UnexpectedPacket/p' "$src/net/Recv/NetRecv.h")
"$cxx" "${flags[@]}" "${stubs[@]}" -c "$src/net/Net_Process.cpp" -o "$tmp/dispatcher.o"
"$cxx" "${flags[@]}" -Wl,--gc-sections "$root/tests/observer_viewport.cpp" "$tmp/"*.o \
    "$src/net/Recv/Recv_Viewport.cpp" "$src/app/core/Runtime_Medium.cpp" "$src/app/core/Legacy_Runtime.cpp" \
    "$src/game/entity/"{CreateCharacter,Entity_Spawn,CharacterAppearance,Character_Motion,Entity_LegacyPoolCleanup,EntityName}.cpp \
    "$src/game/math/"{Geometry,Math_3D}.cpp "$src/game/combat/PlayerAttackSpeed.cpp" \
    "$src/game/terrain/Terrain.cpp" -o "$tmp/client"
"$tmp/client" "$game/client/bin/Client/Content/map/04-LostTower/terrain/Floor1.mlt"
