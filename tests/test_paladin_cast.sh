#!/usr/bin/env bash
# Run from the MuLite root after building GameServer on Linux.
# Usage: tests/test_paladin_cast.sh [server-build-directory] [prepared-game-directory]
set -euo pipefail
game=${2:-Mu-Linux}
build=${1:-"$game/server/out/build/linux-x64-release"}
objects="$build/Source/MuServer"
src="$game/server/Source/MuServer/GameServer"
if [[ ! -f "$objects/libMuData.a" || ! -f "$objects/CMakeFiles/GameServer.dir/GameServer/PaladinSkills.cpp.o" ]]; then
    echo "Build GameServer with the Paladin skills first in $build" >&2
    exit 1
fi
data=$(cd "$game/server/MuServer/Data" && pwd)
tmp=$(mktemp -d tests/.paladin-cast.XXXXXXXX)
trap 'rm -rf -- "$tmp"' EXIT
# Reuse the normal executable's objects except main. Intercept CSocketManager::DataSend
# at link time so real protocol handlers run without opening any network connections.
mapfile -d '' -t server < <(find "$objects/CMakeFiles/GameServer.dir" -name '*.o' \
    ! -name GameServerLinux.cpp.o -print0)
defines=(-DUTF8PROC_STATIC)
if grep -q '^MU_GUARD:BOOL=ON$' "$build/CMakeCache.txt"; then
    defines+=(-DMU_GUARD)
fi
TMPDIR="$tmp" "${CXX:-c++}" -std=c++17 -O0 -ffunction-sections -fdata-sections \
    -Wl,--gc-sections -Wl,--wrap=_ZN14CSocketManager8DataSendEiPhi \
    "${defines[@]}" -I"$src" -I"$src/../Common" tests/paladin_cast.cpp \
    "${server[@]}" "$objects/libMuData.a" -lpthread -o "$tmp/paladin_cast"
# A data loader may call exit(0) before any combat assertion runs.
if [[ -n ${MU_COMBAT_TIMELINE:-} && $MU_COMBAT_TIMELINE != /* ]]; then
    export MU_COMBAT_TIMELINE="$PWD/$MU_COMBAT_TIMELINE"
fi
(cd "$tmp" && ./paladin_cast "$data") | tee "$tmp/result"
grep -q '^Passed E9 ' "$tmp/result" || { echo 'Cast tests ended early' >&2; exit 1; }
