#!/usr/bin/env bash
# Usage: bench_web_paths.sh OLD/client/src NEW/client/src STAGED_CLIENT
# Only the 888 public Data/ names from game startup are recorded. No packets or credentials.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
old=${1:?baseline client/src}
new=${2:?candidate client/src}
assets=${3:?staged client directory}
python3 -B "$root/tools/stage_client.py" --verify "$assets"
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
mkdir "$tmp/SDL3"
: >"$tmp/SDL3/SDL.h"
# Both backends share the same ContentLayers and MEMFS. Keep their directory caches separate.
cmp "$old/platform/ContentLayers.cpp" "$new/platform/ContentLayers.cpp"
cmp "$old/platform/ContentLayers.h" "$new/platform/ContentLayers.h"
sed 's/^namespace Platform {$/namespace Platform::before {/' "$old/platform/SDL3/SDLFileSystem.cpp" >"$tmp/before.inc"
sed 's/^namespace Platform {$/namespace Platform::after {/' "$new/platform/SDL3/SDLFileSystem.cpp" >"$tmp/after.inc"
"${EMXX:-em++}" -std=c++17 -O1 -UNDEBUG -pthread -sENVIRONMENT=node -sEXIT_RUNTIME=1 \
    -sINITIAL_MEMORY=100663296 -sSTACK_SIZE=1048576 -I"$new" -I"$tmp" \
    --embed-file "$assets/Content@/Content" --embed-file "$root/tests/web_open_paths.txt@/paths.txt" \
    "$root/tests/web_reads.cpp" "$new/platform/ContentLayers.cpp" -o "$tmp/reads.js"
"${NODE:-node}" "$tmp/reads.js"
