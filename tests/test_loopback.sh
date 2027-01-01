#!/usr/bin/env bash
# Usage from MuLite root: tests/test_loopback.sh login 100 [Mu-Linux] [release-build]
#                        tests/test_loopback.sh battle 4 [Mu-Linux] [release-build]
#                        tests/test_loopback.sh rejoin 3 [Mu-Linux] [release-build]
# This test deliberately uses wall time and the normal movement and PvP checks.
set -euo pipefail
umask 077
ulimit -c 0
here=$(cd "$(dirname "$0")" && pwd)
mode=${1:?use login, battle or rejoin}
rounds=${2:?positive round count required}
game=$(cd "${3:-Mu-Linux}" && pwd)
build=${4:-"$game/server/out/build/linux-x64-release"}
src="$game/client/src"
server="$build/Source/MuServer"
test -f "$server/libMuData.a"
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
export TMPDIR="$tmp"
cc=${CC:-cc}
cxx=${CXX:-c++}
# Same Linux server objects, including GameServerLinux.cpp. Only override
# bind to restrict all listening sockets to the IPv4 loopback interface.
mapfile -d '' -t objects < <(find "$server/CMakeFiles/GameServer.dir" -name '*.o' -print0)
"$cxx" -std=c++17 -O2 -Wl,--wrap=bind "$here/loopback_bind.cpp" "${objects[@]}" \
    "$server/libMuData.a" -lpthread -o "$tmp/server"
flags=(-std=c++17 -O2 -ffunction-sections -fdata-sections -I"$src")
"$cc" -O2 -c "$src/net/crypto/monocypher.c" -o "$tmp/crypto.o"
"$cxx" "${flags[@]}" -DNDEBUG -c "$src/game/path/PathFinder.cpp" -o "$tmp/path.o"
"$cxx" "${flags[@]}" -Wl,--gc-sections "$here/loopback_peers.cpp" "$tmp/crypto.o" "$tmp/path.o" \
    "$src/net/"{Network,PacketFrame,SecureChannel,ServerTrustCore}.cpp "$src/globals.cpp" \
    "$src/game/"{combat/Combat,terrain/Terrain,math/Geometry,math/Math_3D}.cpp -o "$tmp/peer"
python3 "$here/run_loopback.py" "$game" "$tmp" "$mode" "$rounds"
