#!/usr/bin/env bash
# Exercise the real MEMFS backend. No game assets, GPU or server required.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
src=${1:-"$root/Mu-Linux/client/src"}
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
mkdir "$tmp/SDL3"
: >"$tmp/SDL3/SDL.h" # The filesystem backend uses no SDL APIs on Web.
"${EMXX:-em++}" -std=c++17 -O1 -UNDEBUG -sENVIRONMENT=node -sEXIT_RUNTIME=1 \
    -I"$src" -I"$tmp" "$root/tests/web_paths.cpp" "$src/platform/ContentLayers.cpp" \
    "$src/platform/SDL3/SDLFileSystem.cpp" -o "$tmp/paths.js"
"${NODE:-node}" "$tmp/paths.js"
