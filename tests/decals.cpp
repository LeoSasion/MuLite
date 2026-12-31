// Real effect dispatch, terrain sampling and buffered submission. No GPU or window.
#include "stdafx.h"
#include "game/terrain/TowerGrid.h"
#include "render/BufferedDraw.h"
#include "render/RenderState.h"
#include "render/effects/Particle_Render.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <iterator>
#include <random>

OBJECT Effects[kEffectPoolSize]{};
float WorldTime = 1871.f, Math_DegreesToRadians = 0.017453292f;
namespace TowerGrid { Surface floor{}; }
namespace RenderState {
static Fixed state;
const Fixed& Get() { return state; }
Fixed& Mutable() { return state; }
}
void BeforeRenderTerrainAlphaBitmap(int, float, float, float, float, float*, float, float);
void BeforeTerrain_RenderQuad(float, float, float, int, const float (*)[3], char, float);
void BeforeParticle_PrepareRender();
void BeforeParticle_RenderAll();

namespace {
using BufferedDraw::Vertex;
static_assert(sizeof(Vertex) == 11 * sizeof(float));
struct Trace {
    std::vector<int> commands;
    std::vector<Vertex> vertices;
    Vertex last;
};
Trace traces[2], *capture;
int texture;
size_t checkedVertices;
bool ready, newContext;
}
void GL_SetBlendAdditive() { if (capture) capture->commands.push_back(0); }
void GL_BindTextureSlot(int id)
{
    if (id != texture) BufferedDraw::Flush();
    texture = id;
    if (capture) capture->commands.push_back(id);
}
namespace BufferedDraw::Backend {
bool Initialize()
{
    if (ready && newContext) RenderState::Mutable() = RenderState::Fixed{};
    return ready;
}
void Release() {}
void Suspend() {}
void Submit(unsigned mode, const Vertex* data, size_t count)
{
    assert(texture > 0 && count);
    assert((mode == 7 && count % 4 == 0) || (mode == 4 && count == 3));
    if (capture) {
        capture->commands.push_back(mode);
        capture->commands.push_back(-int(count));
        capture->vertices.insert(capture->vertices.end(), data, data + count);
    }
}
}

template<class Draw>
static void compare(Draw draw)
{
    for (int version : {0, 1}) {
        if (newContext) BufferedDraw::Release();
        auto& trace = traces[version];
        capture = &trace;
        trace.commands.clear();
        trace.vertices.clear();
        texture = 0;
        BufferedDraw::Color4f(.75f, .25f, .125f, .5f);
        BufferedDraw::TexCoord2f(-1.f, 2.f);
        draw(version);
        BufferedDraw::Flush();
        trace.last = BufferedDraw::CaptureAttributes();
    }
    capture = nullptr;
    const auto& a = traces[0];
    const auto& b = traces[1];
    assert(a.commands == b.commands && a.vertices.size() == b.vertices.size());
    assert(a.vertices.empty() ||
           !std::memcmp(a.vertices.data(), b.vertices.data(), a.vertices.size() * sizeof(Vertex)));
    assert(!std::memcmp(&a.last, &b.last, sizeof(Vertex)));
    checkedVertices += a.vertices.size();
}

static void tile(int i, float x, float y)
{
    const float uv[4][3] = {{-.5f, 0.f, 9.f}, {1.f, 0.f, -6.f}, {1.f, 1.f}, {0.f, .75f}};
    const float alpha = (i % 3) * .5f;
    compare([&](int version) {
        GL_BindTextureSlot(1200);
        if (ready && !newContext && i % 4 < 2) {
            // Exercise the pending-mode change on the way into a quad batch.
            BufferedDraw::Begin(BufferedDraw::Primitive::Triangles);
            for (int n = 0; n < 3; ++n) BufferedDraw::Vertex2f(n * .5f, float(n));
            BufferedDraw::End();
        }
        (version ? Terrain_RenderQuad : BeforeTerrain_RenderQuad)
            (x, y, (i % 5) * .75f, i % 7 - 2, uv, i % 2, alpha);
    });
}

static void populate(int count, int kind, unsigned seed)
{
    std::memset(Effects, 0, sizeof(Effects));
    std::mt19937 rng(seed);
    constexpr int mixed[] = {1191, 1200, 1264, 1265};
    for (int i = 0; i < count; ++i) {
        auto& o = Effects[i * kEffectPoolSize / count];
        o.Live = o.Visible = 1;
        o.Type = kind ? kind : mixed[i % 4];
        o.SubType = i % 5;
        o.Scale = o.Type == 1191 ? 1.5f : (50 + rng() % 50) * .04f;
        const int life = o.Type == 1191 ? 10 : o.SubType == 4 ? 60 : 20;
        o.LifeTime = 1 + rng() % life;
        // Both sides of the variant 2 cutoff, including its 11x11 footprint.
        if (kind == 1265 && (i == 2 || i == 7)) o.LifeTime = i == 2 ? 11 : 10;
        o.Position[0] = 16400.f + (rng() % 80000) * .1f;
        o.Position[1] = 500.f + (rng() % 130000) * .1f;
        o.Angle[2] = (rng() % 3600) * .1f;
    }
    std::srand(seed);
}

static void dispatch(int count, int kind, unsigned seed)
{
    static OBJECT before[kEffectPoolSize];
    int next = 0;
    compare([&](int version) {
        populate(count, kind, seed);
        (version ? Particle_PrepareRender : BeforeParticle_PrepareRender)();
        (version ? Particle_RenderAll : BeforeParticle_RenderAll)();
        if (!version) {
            std::memcpy(before, Effects, sizeof(before));
            next = std::rand();
        } else {
            assert(!std::memcmp(before, Effects, sizeof(before)));
            assert(next == std::rand());
        }
    });
    if (kind) {
        const auto& commands = traces[0].commands;
        const int slot = kind == 1265 ? 1264 : kind;
        assert(std::count(commands.begin(), commands.end(), slot) == count);
        assert(!traces[0].vertices.empty());
    }
    // A size-2 flame always covers 7 x 7 unclipped tiles in this fixture.
    if (kind == 1200) assert(traces[0].vertices.size() == size_t(count) * 7 * 7 * 4);
}

static void benchmark(int count, int kind)
{
    constexpr int rounds = 15, blocks = 8;
    const int repeats = (1000 + count - 1) / count;
    std::array<double, rounds> a{}, b{}, changes{};
    for (int round = -1; round < rounds; ++round) {
        // Short ABBA blocks limit drift. Pool setup and sampling are untimed.
        for (int i = 0; i < blocks * 2; ++i) {
            const bool current = (i + i / 2 + round + 1) % 2;
            populate(count, kind, 1053 + round);
            (current ? Particle_PrepareRender : BeforeParticle_PrepareRender)();
            const auto render = current ? Particle_RenderAll : BeforeParticle_RenderAll;
            texture = 0;
            const auto start = std::clock();
            for (int n = 0; n < repeats; ++n) {
                render();
                BufferedDraw::Flush();
            }
            const auto stop = std::clock();
            if (round >= 0)
                (current ? b : a)[round] += 1.e6 * (stop - start) / CLOCKS_PER_SEC / (blocks * repeats);
        }
        if (round >= 0) {
            changes[round] = 100. * (b[round] / a[round] - 1.);
            std::printf("pair %d %d %d %.3f %.3f\n", kind, count, round, a[round], b[round]);
        }
    }
    for (auto* samples : {&a, &b, &changes}) std::sort(samples->begin(), samples->end());
    std::printf("type=%d slots=%d median CPU us/pass %.3f -> %.3f, paired median %+.2f%%\n",
                kind, count, a[rounds/2], b[rounds/2], changes[rounds/2]);
    std::fflush(stdout);
}

int main(int argc, char**)
{
    std::mt19937 rng(729);
    for (float& h : TowerGrid::floor.height) h = (int(rng() % 1000) - 500) * .125f;
    for (float& c : TowerGrid::floor.light) c = (int(rng() % 100) - 20) * .025f;
    // Failed initialization still leaves the last UV / color current.
    for (int i : {0, 1}) tile(i, 186.f, 42.f);
    assert(traces[0].vertices.empty());
    ready = newContext = true;
    tile(0, 186.f, 42.f); // The first successful Begin resets inherited state.
    assert(traces[0].vertices.size() == 4);
    newContext = false;
    for (int i = 0; i < 1024; ++i) {
        float x = 141.f + (rng() % 1200) * .1f, y = -2.f + (rng() % 1600) * .1f;
        tile(i, x, y);
    }
    // Include clipped and fully off-grid draws, degenerate and non-square
    // scales, exact edges and fractional positions, rotation and opacity.
    constexpr float sizes[]{-2, 0, .01f, .5f, .99999f, 1, 1.99f, 2, 3.97f, 5, 8, 16};
    constexpr float xs[]{-501.f, 0, 14799.f, 14800.f, 20200.f, 25499.f, 25500.f, 27100.f};
    constexpr float ys[]{-501.f, 0, 50.f, 7500.f, 15100.f, 25499.f, 25500.f, 27100.f};
    for (int n = 0; n < 2048; ++n) {
        const float x = n < 512 ? xs[n % 8] : float(rng() % 260000) * .1f;
        const float y = n < 512 ? ys[(n / 8) % 8] : float(rng() % 260000) * .1f;
        const float sx = sizes[rng() % std::size(sizes)], sy = sizes[rng() % std::size(sizes)];
        const float angle = n % 2 ? (int(rng() % 7200) - 3600) * .1f : (n % 10) * 45.f;
        float color[]{-.125f, .875f, 1.25f};
        compare([&](int version) {
            (version ? RenderTerrainAlphaBitmap : BeforeRenderTerrainAlphaBitmap)
                (1264, x, y, sx, sy, color, angle, n % 3 * .5f);
        });
    }
    for (int kind : {0, 1191, 1200, 1264, 1265})
        for (int n : {8, 64, kEffectPoolSize}) dispatch(n, kind, rng());
    std::printf("PASS 1027 tiles, 2048 decals, 15 particle passes, %zu submitted vertices, state and RNG\n",
                checkedVertices);
    if (argc > 1) {
        for (int kind : {1191, 1200, 1264, 1265}) benchmark(64, kind);
        for (int count : {8, 64, kEffectPoolSize}) benchmark(count, 0);
    }
}
