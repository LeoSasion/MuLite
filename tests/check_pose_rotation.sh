#!/usr/bin/env bash
# Check the actual pose comparison against the scalar implementation.
# Usage: tests/check_pose_rotation.sh [prepared-tree] [--wasm]
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
game=${1:-"$root/Mu-Linux"}
src="$game/client/src"
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
flags=(-std=c++17 -O3 -UNDEBUG -ffp-contract=off -fno-strict-aliasing
       -ffunction-sections -fdata-sections -Wl,--gc-sections -I"$src")
sources=("$root/tests/pose_rotation.cpp" "$src/game/math/Geometry.cpp")
case ${2:-} in
    --wasm)
        "${EMXX:-em++}" "${flags[@]}" -msimd128 -msse2 -sENVIRONMENT=node -sEXIT_RUNTIME=1 \
            "${sources[@]}" -o "$tmp/pose.js"
        "${NODE:-node}" "$tmp/pose.js"
        ;;
    "")
        "${CXX:-c++}" "${flags[@]}" "${sources[@]}" -o "$tmp/pose"
        "$tmp/pose"
        ;;
    *) echo "Expected --wasm or no second argument" >&2; exit 2 ;;
esac
