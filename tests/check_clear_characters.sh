#!/usr/bin/env bash
# Exercise the installed viewport cleanup without starting the game.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
src=${1:-"$root/Mu-Linux/client/src"}
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
"${CXX:-c++}" -std=c++17 -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections \
  -I"$src" "$root/tests/clear_characters.cpp" "$src/scenes/WorldObjects.cpp" -o "$tmp/clear"
"$tmp/clear"
