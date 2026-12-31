// Linux, from the MuLite root, with src=Mu-Linux/client/src:
// c++ -std=c++17 -O3 -ffunction-sections -fdata-sections -I"$src" tests/ground_hover.cpp "$src/platform/input/Mouse_Hover.cpp" -Wl,--gc-sections -o hover
// ./hover --bench
#include "stdafx.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <random>

DWORD MouseX, MouseY;
alignas(4) BYTE Items[1000 * GROUND_ITEM_STRIDE];
static BYTE expected[sizeof(Items)];
static_assert(72 + offsetof(OBJECT, Light) == 304);

// The previous two passes, with independent byte offsets for the RGB values.
static int reference()
{
    for (int i = 0; i < 1000; ++i) {
        auto* slot = Items + i * GROUND_ITEM_STRIDE;
        if (slot[72] && AsObject(slot + 72)->Visible) {
            const DWORD dim[3] = {0x3e4ccccd, 0x3e4ccccd, 0x3e4ccccd};
            std::memcpy(slot + 304, dim, sizeof(dim));
        }
    }
    int best = -1, limit = 24 * 24 + 1;
    for (int i = 0; i < 1000; ++i) {
        auto* slot = Items + i * GROUND_ITEM_STRIDE;
        if (slot[72] && AsObject(slot + 72)->Visible) {
            short xy[2];
            std::memcpy(xy, slot + 164, sizeof(xy));
            const auto x = std::int64_t(xy[0]) - int(MouseX);
            const auto y = std::int64_t(xy[1]) - int(MouseY);
            if (std::abs(x) > 24 || std::abs(y) > 24) continue;
            const int d = int(x*x + y*y);
            if (d < limit) { best = i; limit = d; }
        }
    }
    if (best >= 0) {
        const DWORD bright[3] = {0x3fc00000, 0x3fc00000, 0x3fc00000};
        std::memcpy(Items + best * GROUND_ITEM_STRIDE + 304, bright, sizeof(bright));
    }
    return best;
}

static void place(int i, int x, int y, bool live = true, bool visible = true)
{
    auto* slot = Items + i * GROUND_ITEM_STRIDE;
    slot[72] = live;
    AsObject(slot + 72)->Visible = visible;
    const short xy[2] = {short(x), short(y)};
    std::memcpy(slot + 164, xy, sizeof(xy));
}

static void check(int known = -2)
{
    static BYTE original[sizeof(Items)];
    std::memcpy(original, Items, sizeof(Items));
    const int before = reference();
    std::memcpy(expected, Items, sizeof(Items));
    std::memcpy(Items, original, sizeof(Items));
    const int after = ItemOnGround_HoverTest();
    if (before != after || (known != -2 && after != known) || std::memcmp(Items, expected, sizeof(Items))) {
        std::fprintf(stderr, "hover mismatch at %u,%u: reference %d, current %d\n",
                     unsigned(MouseX), unsigned(MouseY), before, after);
        std::exit(1);
    }
}

static void fillPool(std::mt19937& rng, unsigned percent)
{
    for (int i = 0; i < 1000; ++i) {
        const int x = int(rng() % 960) - 100, y = int(rng() % 680) - 100;
        const bool active = rng() % 100 < percent;
        place(i, x, y, active, active);
    }
}

static void benchmark(std::mt19937& rng)
{
    constexpr int queries = 8192;
    for (unsigned percent : {0u, 1u, 10u, 50u, 100u}) {
        fillPool(rng, percent);
        std::array<double, 11> samples[2];
        unsigned sums[2]{};
        for (int round = 0; round < 12; ++round) {
            for (int k = 0; k < 2; ++k) {
                const int run = k ^ (round & 1);
                const auto hover = run ? ItemOnGround_HoverTest : reference;
                const auto start = std::clock();
                for (int j = 0; j < queries; ++j) {
                    MouseX = (j * 13) % 640;
                    MouseY = (j * 71) % 480;
                    sums[run] += unsigned(hover() + 1);
                }
                const auto ticks = std::clock() - start;
                if (round) samples[run][round-1] = ticks * 1e9 / CLOCKS_PER_SEC / queries;
            }
        }
        if (sums[0] != sums[1]) std::exit(1);
        for (auto& row : samples) std::sort(row.begin(), row.end());
        std::printf("%3u%% visible: %.1f -> %.1f CPU ns/query, checksum %u\n",
                    percent, samples[0][5], samples[1][5], sums[0]);
    }
}

int main(int argc, char** argv)
{
    MouseX = 100; MouseY = 100;
    check(-1);
    place(0, 100, 100, false, true);
    place(1, 100, 100, true, false);
    place(2, 124, 101); // 24^2 + 1 is outside.
    check(-1);
    place(999, 124, 100);
    check(999);
    place(3, 100, 76); // Equal distance picks the first visible slot.
    check(3);
    place(999, 100, 100);
    check(999);
    MouseX = 0;
    check(-1); // Clear the previous highlight.
    place(1, -32768, -32768);
    MouseX = MouseY = 4096;
    check(-1); // Offscreen distance exceeds signed 32-bit range.
    MouseX = MouseY = 0x80000000u;
    check(-1);
    std::mt19937 rng(42);
    for (int n = 0; n < 4096; ++n) {
        if (n % 16 == 0) std::memset(Items, n / 16, sizeof(Items));
        fillPool(rng, n % 101);
        MouseX = rng() % 800;
        MouseY = rng() % 480;
        place(n % 1000, int(MouseX), int(MouseY), n % 3 == 0, n % 4 == 0);
        check();
    }
    std::puts("PASS 4104 picks and complete pool byte comparisons");
    if (argc == 2 && !std::strcmp(argv[1], "--bench")) benchmark(rng);
}
