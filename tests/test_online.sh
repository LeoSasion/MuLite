#!/usr/bin/env bash
# Linux. Usage from MuLite root: tests/test_online.sh [prepared-game-directory]
set -euo pipefail
src=${1:-Mu-Linux}/client/src
tmp=$(mktemp -d tests/.online.XXXXXXXX)
trap 'rm -rf -- "$tmp"' EXIT
export TMPDIR="$tmp"
flags=(-std=c++17 -O2 -ffunction-sections -fdata-sections -I"$src")
"${CXX:-c++}" "${flags[@]}" -DNDEBUG -c "$src/game/path/PathFinder.cpp" -o "$tmp/path.o"
check() {
    local test=$1
    shift
    "${CXX:-c++}" "${flags[@]}" -Wl,--gc-sections "tests/$test.cpp" "$@" -o "$tmp/$test"
    "$tmp/$test"
}
check inventory_snapshot "$src/game/item/Item_Inventory.cpp"
check move_packet "$src/game/combat/Combat.cpp" "$tmp/path.o"
check chase "$src/game/combat/Combat.cpp" "$tmp/path.o"
check respawn "$src/game/core/Player_InputTick.cpp" "$src/net/Recv/Recv_Character.cpp" \
    "$src/app/core/Legacy_Runtime.cpp" "$src/game/entity/Entity_Spawn.cpp" "$src/game/core/HeroVitals.cpp" "$src/ui/hud/MiniMap.cpp" \
    "$src/game/path/AutoWalk.cpp" "$tmp/path.o"
check projectiles "$src/game/combat/Combat_Projectiles.cpp" "$src/game/item/ItemGlow.cpp"
