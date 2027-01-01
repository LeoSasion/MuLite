// Actual MLT1 prop allocation, bucket links, registry and deletion. Only model
// release, textures and sprite cleanup are mocked. No render context is needed.
#include "stdafx.h"
#include "scenes/ObjectRegistry.h"
#include "game/terrain/TowerFloor.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <vector>

static BMD models[160]{};
std::uintptr_t Models = reinterpret_cast<std::uintptr_t>(models);
SceneObjectCell g_ObjectBucketGrid[256]{};
DamagePoint DAT_07c80110[kDamagePointCount]{};
OBJECT Boids[TowerBatCount]{};
void BMD__Release(BMD*) {}
void UnloadImage(int) {}
void ClearWorldSprites() {}

namespace {
using Props = std::vector<TowerFloor::Object>;

void CheckLinks() {
    float pos[3]{18000.f, 7500.f, 0.f}, angle[3]{};
    auto create = [&] { return AsObject(CreateObject(1, pos, angle, 1.f)); };
    auto* a = create();
    auto* b = create();
    auto* c = create();
    auto& cell = g_ObjectBucketGrid[a->SceneCell];
    assert(cell.Head == a && cell.Tail == c);
    Entity_GridUnlink(b, &cell);
    assert(a->SceneNext == c && c->ScenePrevious == a);
    Entity_GridUnlink(a, &cell);
    assert(cell.Head == c && !c->ScenePrevious);
    auto* d = create();
    Entity_GridUnlink(d, &cell);
    assert(cell.Tail == c && !c->SceneNext);
    Entity_GridUnlink(c, &cell);
    assert(!cell.Head && !cell.Tail && SceneObjects::Generations().empty());
    // Re-register exactly the same address. Old render samples must not follow it.
    OBJECT slot{};
    SceneObjects::Register(&slot);
    const auto old = SceneObjects::Generation(&slot);
    SceneObjects::Unregister(&slot);
    assert(!SceneObjects::Contains(&slot) && SceneObjects::Generation(&slot) == 0);
    SceneObjects::Register(&slot);
    assert(SceneObjects::Contains(&slot) && SceneObjects::Generation(&slot) != old);
    SceneObjects::Unregister(&slot);
}

void Install(Props& props) {
    for (auto& o : props)
        if (!CreateObject(o.type, o.position, o.angle, o.scale)) std::abort();
}

void Replay(Props& props, int cycles) {
    for (int t = 0; t < cycles; ++t) {
        const auto version = SceneObjects::Version();
        Install(props);
        assert(SceneObjects::Version() == version + props.size());
        assert(SceneObjects::Generations().size() == props.size());
        OBJECT* next[256]{};
        OBJECT* prior[256]{};
        for (int n = 0; n < 256; ++n) next[n] = AsObject(g_ObjectBucketGrid[n].Head);
        for (const auto& o : props) {
            const int n = int(o.position[0]*.000625f)*16 + int(o.position[1]*.000625f);
            assert(n >= 0 && n < 256);
            const auto* node = next[n];
            assert(node && node->ScenePrevious == prior[n] && node->SceneCell == n);
            assert(SceneObjects::Contains(node) && SceneObjects::Generation(node));
            assert(node->Live && node->Type == o.type && node->Scale == o.scale);
            assert(!std::memcmp(node->Position, o.position, sizeof(o.position)));
            assert(!std::memcmp(node->Angle, o.angle, sizeof(o.angle)));
            prior[n] = next[n];
            next[n] = node->SceneNext;
        }
        for (int n = 0; n < 256; ++n)
            assert(!next[n] && prior[n] == g_ObjectBucketGrid[n].Tail);
        DeleteObjects();
        for (const auto& cell : g_ObjectBucketGrid) assert(!cell.Head && !cell.Tail);
        assert(SceneObjects::Generations().empty());
        assert(SceneObjects::Version() == version + 2*props.size());
    }
}

void Measure(Props& props) {
    constexpr int loops = 200;
    std::clock_t install = 0, remove = 0;
    for (int t = -5; t < loops; ++t) {
        const auto start = std::clock();
        Install(props);
        const auto middle = std::clock();
        DeleteObjects();
        const auto end = std::clock();
        if (t >= 0) {
            install += middle - start;
            remove += end - middle;
        }
    }
    const double us = 1.e6 / CLOCKS_PER_SEC / loops;
    std::printf("%.3f %.3f\n", install * us, remove * us);
}
}

int main(int argc, char** argv) {
    assert(argc == 3);
    auto* file = std::fopen(argv[1], "rb");
    TowerFloor::Data floor;
    if (!file || !TowerFloor::Read(file, floor) || std::fclose(file)) return 1;
    if (!std::strcmp(argv[2], "bench")) {
        Measure(floor.objects);
        return 0;
    }
    CheckLinks();
    int cycles = std::atoi(argv[2]);
    assert(cycles > 0);
    Replay(floor.objects, cycles);
    std::printf("PASS %zu props x %d cycles, all 256 buckets, link order, generation and removal\n",
                floor.objects.size(), cycles);
}
