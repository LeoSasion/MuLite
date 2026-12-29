#!/usr/bin/env bash
# Run from the MuLite root after building the default Linux GameServer.
set -euo pipefail
game=${2:-Mu-Linux}
build=${1:-"$game/server/out/build/linux-x64-release"}
src="$game/server/Source/MuServer/GameServer"
objects="$build/Source/MuServer"
test -f "$objects/libMuData.a" || { echo "Build GameServer first in $build" >&2; exit 1; }
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
mapfile -d '' -t server < <(find "$objects/CMakeFiles/GameServer.dir" -name '*.o' \
    ! -name GameServerLinux.cpp.o ! -name Arena.cpp.o -print0)
"${CXX:-c++}" -std=c++17 -O0 -ffunction-sections -fdata-sections -Wl,--gc-sections \
    -DMU_GUARD -DUTF8PROC_STATIC -I"$src" -I"$src/../Common" -I"$game/client/src" \
    tests/paladin.cpp "${server[@]}" "$objects/libMuData.a" -lpthread -o "$tmp/paladin"
"$tmp/paladin" "$game/server/MuServer/Data/Item/Item.txt"

"${CXX:-c++}" -std=c++17 -O2 -I"$game/client/src" tests/paladin_visuals.cpp \
    "$game/client/src/render/Texture/ImageCodec.cpp" -o "$tmp/visuals"
"$tmp/visuals" "$tmp/cape.jpg"
