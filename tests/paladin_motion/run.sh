#!/usr/bin/env bash
# Linux, C++17. Usage: tests/paladin_motion/run.sh [paladin-motion.bin] [Mu-Linux] [paladin-sword.bin]
# No motion files or server build required. A prepared tree enables the full pose test.
set -euo pipefail
tests=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$tests/../.." && pwd)
src="${2:-$root/Mu-Linux}/client/src"
tmp=$(mktemp -d "$tests/.build.XXXXXXXX")
trap 'rm -rf -- "$tmp"' EXIT
export TMPDIR="$tmp"
if [[ ! -d "$src" && $# -lt 2 ]]; then
    # A bare MuLite checkout only contains the patch. Extract the new,
    # standalone headers into a temporary tree without fetching any assets.
    git init -q "$tmp"
    git -C "$tmp" apply --include=client/src/game/entity/PaladinDisplace.h \
        --include=client/src/game/entity/PaladinTravel.h \
        --include=client/src/game/entity/PaladinSword.h --include=client/src/game/entity/PaladinTracks.h \
        "$root/release/patches/client/game/entity.patch"
    src="$tmp/client/src"
fi
flags=(-std=c++17 -O2 -I"$src")
"${CXX:-c++}" "${flags[@]}" -Wall -Wextra -Wpedantic "$tests/bank_test.cpp" -o "$tmp/bank"
"$tmp/bank" "$tmp/test.bin" "${1:-}"
"${CXX:-c++}" "${flags[@]}" -Wall -Wextra -Wpedantic "$tests/sword_test.cpp" -o "$tmp/sword"
"$tmp/sword" "$tmp/sword.bin" "${3:-}"
"${CXX:-c++}" "${flags[@]}" -Wall -Wextra -Wpedantic -I"$root/tools/paladin_motion" "$tests/travel_test.cpp" -o "$tmp/travel"
"$tmp/travel"
if [[ "$src" == "$tmp/client/src" ]]; then
    echo "Skipping engine poses until tools/prepare.py --apply supplies Mu-Linux."
    exit 0
fi

# The linker keeps the engine's pose path and math without a renderer or game loop.
"${CXX:-c++}" "${flags[@]}" -ffunction-sections -fdata-sections -Wl,--gc-sections \
    "$tests/pose_test.cpp" "$src/render/Render_LegacyTransforms.cpp" \
    "$src/game/math/Geometry.cpp" -o "$tmp/pose"
"$tmp/pose" "$tmp/test.bin"
