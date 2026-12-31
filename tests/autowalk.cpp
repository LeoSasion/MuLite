// check_pathfinding.py extracts the two BuildPath implementations verbatim.
#include "game/terrain/TowerGrid.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <queue>
#include <random>
#include <vector>

namespace TowerGrid { Surface floor{}; }
struct WalkState {
    int m_TargetX, m_TargetY, m_Index, m_Count;
    unsigned char m_PathX[TowerGrid::Count], m_PathY[TowerGrid::Count];
};
namespace before {
#include "before.inc"
}
namespace after {
#include "after.inc"
}

struct Route { int x, y, tx, ty; };
template<class Walker> static bool Run(Walker& w, Route q)
{
    w.m_TargetX = q.tx;
    w.m_TargetY = q.ty;
    return w.BuildPath(q.x, q.y);
}

static void Compare()
{
    before::CAutoWalk a{};
    after::CAutoWalk b{};
    unsigned count = 0, success = 0;
    auto compare = [&](Route q) {
        a.m_Index = b.m_Index = 3;
        const bool found = Run(a, q);
        if (found != Run(b, q) || a.m_Count != b.m_Count || a.m_Index != b.m_Index ||
            std::memcmp(a.m_PathX, b.m_PathX, sizeof(a.m_PathX)) ||
            std::memcmp(a.m_PathY, b.m_PathY, sizeof(a.m_PathY))) {
            std::fprintf(stderr, "Route %u mismatch (%d,%d) to (%d,%d)\n", count, q.x, q.y, q.tx, q.ty);
            std::abort();
        }
        ++count;
        success += found;
        return found;
    };
    auto& wall = TowerGrid::floor.wall;
    for (int cell = 0; cell < 256; ++cell) {
        wall[1] = cell;
        assert(before::Walkable(149, 0) == after::Walkable(149, 0));
    }
    wall[1] = wall[TowerGrid::Width] = LiteMaps::Blocked;
    assert(!compare({148, 0, 149, 1}));
    wall[1] = 0x21;
    assert(compare({148, 0, 149, 1}));
    TowerGrid::Occupy(149, 1);
    assert(!compare({148, 0, 149, 1}));
    TowerGrid::ClearOccupants();
    assert(compare({148, 0, 149, 1}));
    assert(!compare({148, 0, 148, 0}));
    assert(!compare({147, 0, 255, 151}));
    assert(!compare({148, 0, 256, 0}));
    assert(!compare({148, 0, 255, 152}));

    // Alternating end gates force a route costing more than 65,535.
    for (int y = 1; y < TowerGrid::Height; y += 2) {
        std::fill_n(wall + y * TowerGrid::Width, TowerGrid::Width, LiteMaps::Blocked);
        wall[TowerGrid::Index((y & 2) ? 148 : 255, y)] = 0;
    }
    assert(compare({148, 0, 148, 151}) && a.m_Count > 7000);
    assert(compare({148, 151, 148, 0}));

    std::mt19937 rng(73);
    auto pick = [&](int n) { return int(rng() % n); };
    for (int i = 0; i < 1024; ++i) {
        if (i % 64 == 0) {
            constexpr unsigned char attrs[] = {1, 2, 3, 4, 12, 32, 33, 34};
            for (auto& c : wall) c = pick(100) < i % 43 ? attrs[pick(8)] : 0;
        }
        const int x = 148 + pick(108), y = pick(152);
        if (i % 2) compare({x, y, x + pick(19) - 9, y + pick(19) - 9});
        else compare({x, y, 148 + pick(108), pick(152)});
    }
    std::printf("PASS AutoWalk %u routes, %u successful, same index, count and both buffers\n", count, success);
}

template<class Walker> static unsigned Measure(const std::vector<Route>& queries, int repeats)
{
    Walker w{};
    unsigned total = 0;
    for (int i = 0; i < repeats; ++i)
        for (auto q : queries)
            if (Run(w, q)) total += w.m_Count;
    return total;
}

static void Benchmark(int radius, int blocked, int repeats)
{
    std::mt19937 rng(73);
    auto pick = [&](int n) { return int(rng() % n); };
    for (auto& cell : TowerGrid::floor.wall) cell = pick(100) < blocked ? LiteMaps::Blocked : 0;
    std::vector<Route> queries(radius ? 128 : 64);
    for (auto& q : queries) {
        int x = 180 + pick(44), y = 32 + pick(88);
        auto offset = [&]() { return pick(2 * radius + 1) - radius; };
        if (radius) q = {x, y, x + offset(), y + offset()};
        else q = {148 + pick(30), pick(40), 226 + pick(30), 112 + pick(40)};
        TowerGrid::floor.wall[TowerGrid::Index(q.tx, q.ty)] = 0;
    }
    using Sample = std::array<double, 9>;
    Sample times[2];
    unsigned reference = 0;
    for (int k = -1; k < int(times[0].size()); ++k)
        for (int side = 0; side < 2; ++side) {
            const int v = side ^ ((k + 1) % 2);
            auto measure = v ? Measure<after::CAutoWalk> : Measure<before::CAutoWalk>;
            const auto start = std::clock();
            const auto sum = measure(queries, repeats);
            const auto elapsed = std::clock() - start;
            if (k < 0 && !side) reference = sum;
            assert(sum == reference);
            if (k >= 0) times[v][k] = 1e9 * elapsed / CLOCKS_PER_SEC / (queries.size() * repeats);
        }
    for (auto& t : times) std::sort(t.begin(), t.end());
    std::printf("AutoWalk span=%d (0=cross-grid) walls=%d%% queries=%zu %.1f -> %.1f median CPU ns/route\n",
                radius, blocked, queries.size() * repeats, times[0][4], times[1][4]);
}

int main(int argc, char** argv)
{
    Compare();
    if (argc == 2 && !std::strcmp(argv[1], "--bench"))
        for (int walls : {0, 15}) {
            Benchmark(5, walls, 128);
            Benchmark(30, walls, 16);
            Benchmark(0, walls, 1);
        }
}
