#!/usr/bin/env bash
# Requires the Web build's emsdk and Node. No browser, GPU or game server required.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
src=${1:-"$root/Mu-Linux/client/src"}
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
mkdir "$tmp/SDL3"
: >"$tmp/SDL3/SDL.h" # Native surface declarations are unused under Emscripten.
"${EMXX:-em++}" -std=c++17 -O1 -UNDEBUG --use-port=emdawnwebgpu -sENVIRONMENT=node \
    -I"$src" -I"$tmp" "$root/tests/world_frame.cpp" -o "$tmp/world.js"
for mode in loading reordered failed; do "${NODE:-node}" "$tmp/world.js" "$mode"; done
echo "WebGPU startup callbacks passed"
