#!/usr/bin/env bash
# Compare the production forge planner with a scalar reference. No server build required.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
args=()
if [[ ${1:-} == --bench ]]; then args=(--bench); shift; fi
patch=${1:-"$root/release/patches/server/source.patch"}
tmp=$(mktemp -d "$root/tests/.forge-space.XXXXXXXX")
trap 'rm -rf -- "$tmp"' EXIT
smith=server/Source/MuServer/GameServer/ArenaSmith.cpp
(cd "$tmp" && git init -q && git apply --include="$smith") < "$patch"
sed -n '/^class Space {$/,/^};$/p' "$tmp/$smith" > "$tmp/space.inc"

cat > "$tmp/check.cpp" <<'CPP'
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <cstring>
#include <random>

using BYTE = std::uint8_t;
constexpr BYTE Empty = 255;
constexpr int INVENTORY_WEAR_SIZE = 12, INVENTORY_SIZE = 76;
constexpr bool INVENTORY_MAIN_RANGE(int i) { return i >= 12 && i < 76; }
struct ITEM_INFO { int Width, Height; };
using Bag = std::array<BYTE, 64>;
struct Player { BYTE* InventoryMap; };
using LPOBJ = Player*;
#include "space.inc"

static BYTE reference(const Bag& cells, int w, int h)
{
    if (w <= 0 || h <= 0 || w > 8 || h > 8) return Empty;
    for (int y = 0; y + h <= 8; ++y)
        for (int x = 0; x + w <= 8; ++x) {
            bool fits = true;
            for (int j = 0; j < h && fits; ++j)
                for (int i = 0; i < w; ++i)
                    if (cells[(y+j)*8+x+i] != Empty) { fits = false; break; }
            if (fits) return BYTE(12 + y*8 + x);
        }
    return Empty;
}

static void benchmark()
{
    constexpr ITEM_INFO shapes[] = {{1,3},{2,3},{2,4},{2,2},{1,1},{1,2},{4,3},{2,1},{2,5},{3,3}};
    std::mt19937 rng(42);
    std::array<Bag, 2048> bags;
    for (unsigned occupied = 0; occupied <= 100; occupied += 20) {
        for (auto& bag : bags)
            for (auto& c : bag) c = rng()%100 < occupied ? BYTE(rng()%255) : Empty;
        std::array<double, 7> times;
        unsigned sum = 0;
        for (double& ms : times) {
            const auto start = std::clock();
            for (int r = 0; r < 60; ++r) for (unsigned n = 0; n < bags.size(); ++n) {
                Player player{bags[n].data()};
                Space space(&player, BYTE(n%80), &shapes[n%10]);
                for (auto& shape : shapes) {
                    const auto pos = space.Place(shape);
                    sum += pos;
                    if (pos == Empty) break;
                }
            }
            ms = 1000.0*(std::clock()-start)/CLOCKS_PER_SEC;
        }
        std::sort(times.begin(), times.end());
        std::printf("%3u%% occupied, 122880 plans: %.2f CPU ms, checksum %u\n", occupied, times[3], sum);
    }
}

int main(int argc, char** argv)
{
    std::mt19937 random(42);
    for (int n = 0; n < 4096; ++n) {
        Bag bag;
        for (auto& c : bag) c = random() % 8 < unsigned(n % 9) ? BYTE(random() % 255) : Empty;
        const Bag original = bag;
        Player player{bag.data()};
        const BYTE slot = n % 79 < 77 ? BYTE(n % 79) : Empty;
        const ITEM_INFO base{int(random() % 11) - 1, int(random() % 11) - 1};
        const bool useBase = n % 5 != 0;
        Space space(&player, slot, useBase ? &base : nullptr);
        Bag freed = original;
        const int x = (slot - 12) % 8, y = (slot - 12) / 8;
        if (useBase && INVENTORY_MAIN_RANGE(slot) && base.Width > 0 && base.Height > 0 &&
            x + base.Width <= 8 && y + base.Height <= 8)
            for (int j = 0; j < base.Height; ++j)
                std::fill_n(freed.begin() + (y+j)*8 + x, base.Width, Empty);
        for (int w = -1; w <= 9; ++w)
            for (int h = -1; h <= 9; ++h) {
                const auto expected = reference(freed, w, h);
                assert(space.Place({w,h}) == expected);
                assert(space.Place({w,h}) == expected);
            }
        assert(bag == original);
    }
    std::printf("PASS 4096 bags, 121 shapes, cached results, source bounds and immutability (%zu bytes)\n", sizeof(Space));
    if (argc == 2 && !std::strcmp(argv[1], "--bench")) benchmark();
}
CPP
"${CXX:-c++}" -std=c++17 -O3 -Wall -Wextra "$tmp/check.cpp" -o "$tmp/check"
"$tmp/check" "${args[@]}"
