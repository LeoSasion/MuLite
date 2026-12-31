// Linux: link with game/path/PathFinder.cpp using -DNDEBUG -ffunction-sections
// -Wl,--gc-sections so entity movement and debug logging are not required.
#include "game/terrain/TowerGrid.h"
#include <algorithm>
#include <array>
#include <ctime>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>

namespace TowerGrid { Surface floor{}; }
unsigned int Path_FindRoute(int, int, int, int, unsigned char*, float);

using Path = std::array<unsigned char, 33>;
static void Check(bool ok)
{
    if (!ok) {
        std::fputs("Path_FindRoute regression\n", stderr);
        std::abort();
    }
}

static void TestRoutes()
{
    Path path;
    path.fill(0xa5);
    const Path sentinel = path;
    Check(!Path_FindRoute(202, 75, 204, 75, path.data(), 3.f) && path == sentinel);
    Check(!Path_FindRoute(147, 0, 148, 0, path.data(), 0.f) && path == sentinel);
    Check(Path_FindRoute(202, 75, 204, 75, path.data(), 2.f));
    Check(path[2] == 2 && path[4] == 203 && path[19] == 75);

    // Alternate origins on both outer rows. Every search overwrites a
    // different predecessor chain and returns only the first 14 steps.
    constexpr int last = TowerGrid::Height - 1;
    for (int pass = 0; pass < 32; ++pass) {
        const int x = pass & 1 ? 255 : TowerGrid::Left;
        const int y = pass & 2 ? last : 0;
        Check(Path_FindRoute(x, y, x, last - y, path.data(), 0.f));
        Check(!path[0] && !path[1] && path[2] == 15);
        for (int i = 0; i < 15; ++i)
            Check(path[3+i] == x && path[18+i] == (y ? last - i : i));
    }

    // A blocked diagonal at the corner cannot be reached through two walls.
    auto& wall = TowerGrid::floor.wall;
    wall[1] = wall[TowerGrid::Width] = LiteMaps::Blocked;
    const auto previous = path;
    Check(!Path_FindRoute(148, 0, 149, 1, path.data(), 0.f) && path == previous);
    wall[1] = 0x20;
    Check(Path_FindRoute(148, 0, 149, 1, path.data(), 0.f) && path[2] == 2);
    wall[1] = wall[TowerGrid::Width] = 0;
    Check(Path_FindRoute(151, 0, 147, 0, path.data(), 0.f));
    Check(path[2] == 4 && path[6] == 148 && path[21] == 0);
}

#if defined(COMPARE_ROUTES)
unsigned int BeforeRoute(int, int, int, int, unsigned char*, float);
static void Compare()
{
    std::mt19937 rng(73);
    auto pick = [&](int n) { return static_cast<int>(rng() % n); };
    unsigned successes = 0;
    for (int i = 0; i < 10000; ++i) {
        if (i % 125 == 0) {
            constexpr unsigned char attrs[] = {1, 2, 3, 4, 12, 32, 33, 34};
            for (auto& wall : TowerGrid::floor.wall)
                wall = pick(100) < i % 37 ? attrs[pick(8)] : 0;
        }
        const int x = 148 + pick(108), y = pick(152);
        const int tx = i % 3 ? x + pick(19) - 9 : 120 + pick(136);
        const int ty = i % 3 ? y + pick(19) - 9 : pick(170);
        const float radius = i % 2 ? float(pick(10)) : 0.f;
        Path a, b;
        a.fill(i % 256);
        b = a;
        auto before = BeforeRoute(x, y, tx, ty, a.data(), radius);
        auto after = Path_FindRoute(x, y, tx, ty, b.data(), radius);
        Check(before == after && a == b);
        successes += before;
    }
    std::printf("PASS 10000 routes, %u successful, all 33 output bytes identical\n", successes);
}
#endif

static void Benchmark(int span, int blocked, decltype(&Path_FindRoute) route)
{
    std::mt19937 rng(73);
    auto pick = [&](int n) { return static_cast<int>(rng() % n); };
    for (auto& cell : TowerGrid::floor.wall) cell = pick(100) < blocked ? LiteMaps::Blocked : 0;
    struct Route { int x, y, tx, ty; };
    std::array<Route, 256> queries;
    for (auto& q : queries) {
        const int x = 180 + pick(44), y = 32 + pick(88);
        auto offset = [&] { return pick(span * 2 + 1) - span; };
        q = span ? Route{x, y, x + offset(), y + offset()} : Route{x, y, x + 1, y};
    }
    Path path{};
    unsigned checksum = 0;
    std::array<double, 9> times;
    constexpr int repeats = 32;
    for (auto& time : times) {
        const auto start = std::clock();
        for (int i = 0; i < repeats; ++i)
            for (auto q : queries)
                if (route(q.x, q.y, q.tx, q.ty, path.data(), 0.f)) checksum += path[2];
        const auto elapsed = std::clock() - start;
        time = 1e9 * elapsed / CLOCKS_PER_SEC / (queries.size() * repeats);
    }
    std::sort(times.begin(), times.end());
    std::printf("span=%d walls=%d%% median=%.1f CPU ns/route checksum=%u\n",
                span, blocked, times[times.size() / 2], checksum);
}

int main(int argc, char** argv)
{
    TestRoutes();
    std::puts("PASS path boundaries, scratch reuse, radius, corners and partial paths");
#if defined(COMPARE_ROUTES)
    Compare();
#endif
    if (argc == 2 && std::strcmp(argv[1], "--bench") == 0) {
        auto measure = [](int span, int walls) {
#if defined(COMPARE_ROUTES)
            std::printf("baseline ");
            Benchmark(span, walls, BeforeRoute);
#endif
            std::printf("current  ");
            Benchmark(span, walls, Path_FindRoute);
        };
        measure(0, 0); // one step east
        for (int walls : {0, 15})
            for (int span : {5, 30}) measure(span, walls);
    }
}
