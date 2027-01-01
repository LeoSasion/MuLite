#!/usr/bin/env bash
# Linux. Exercise private queue helpers compiled from the staged client.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
src=${1:-"$here/../Mu-Linux"}/client/src
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
"${CXX:-c++}" -std=c++17 -O2 -fno-strict-aliasing -ffunction-sections -fdata-sections \
    -I"$src" "$here/chat_lifetime.cpp" "$src/app/core/Legacy_Runtime.cpp" \
    -Wl,--gc-sections -o "$tmp/chat"
"$tmp/chat"
