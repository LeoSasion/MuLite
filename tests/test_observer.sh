#!/usr/bin/env bash
# Linux, from the project root. Use the matching release GameServer build.
set -euo pipefail
game=${1:-Mu-Linux}
build=${2:-"$game/server/out/build/linux-x64-release"}
tmp=$(mktemp -d tests/.observer.XXXXXXXX)
trap 'rm -rf -- "$tmp"' EXIT
export TMPDIR="$tmp"
src="$game/client/src"
flags=(-std=c++17 -O2 -ffunction-sections -fdata-sections -I"$src")
cxx=${CXX:-c++}
"$cxx" "${flags[@]}" -DNDEBUG -c "$src/game/path/PathFinder.cpp" -o "$tmp/path.o"
"$cxx" "${flags[@]}" -Wl,--gc-sections tests/observer.cpp "$tmp/path.o" \
    "$src/net/Recv/Recv_Viewport.cpp" "$src/game/entity/Character_Motion.cpp" \
    "$src/game/combat/Combat.cpp" "$src/game/math/Geometry.cpp" \
    "$src/game/math/Math_3D.cpp" "$src/game/terrain/Terrain.cpp" -o "$tmp/client"
"$tmp/client" "$game/client/bin/Client/Content/map/04-LostTower/terrain/Floor1.mlt" "$tmp/routes"

src="$game/server/Source/MuServer/GameServer"
objects="$build/Source/MuServer"
mapfile -d '' -t server < <(find "$objects/CMakeFiles/GameServer.dir" -name '*.o' \
    ! -name GameServerLinux.cpp.o -print0)
defines=(-DUTF8PROC_STATIC)
if grep -q '^MU_GUARD:BOOL=ON$' "$build/CMakeCache.txt"; then
    defines+=(-DMU_GUARD)
fi
"$cxx" -std=c++17 -O2 -Wl,--wrap=_ZN14CSocketManager8DataSendEiPhi \
    -Wl,--wrap=_ZNSt6chrono3_V212steady_clock3nowEv "${defines[@]}" \
    -I"$src" -I"$src/../Common" tests/observer_server.cpp "${server[@]}" \
    "$objects/libMuData.a" -lpthread -o "$tmp/server"
data=$(cd "$game/server/MuServer/Data" && pwd)
(cd "$tmp" && ./server "$data" routes) | tee "$tmp/result"
grep -q '^PASS 4704 ' "$tmp/result"
