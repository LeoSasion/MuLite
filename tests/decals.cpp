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
#include <cstdlib>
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
void BeforeParticle_InvalidateRender(const void*);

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

// Unknown types still issue a blend call. Mix them on each side of the
// handled IDs, with distinct positions to expose unstable ordering of ties.
static void fillDispatch(int count, int every, unsigned seed)
{
    if (every < 0) {
        populate(count, 189, seed);
        return;
    }
    populate(count, 0, seed);
    constexpr int other[]{1266, 1190, 1199, 1201, 1263, 0, 189, 1192, 32767, -1};
    constexpr int draw[]{1265, 1191, 1200, 1264};
    for (int i = 0; i < count; ++i) {
        auto& o = Effects[i * kEffectPoolSize / count];
        o.Type = every && i % every == 0 ? draw[(i / every) % 4] : other[i % std::size(other)];
        o.LifeTime = 5 + i % 14;
    }
}

static void exerciseSamples(int count, int every, unsigned seed)
{
    static OBJECT before[4][kEffectPoolSize];
    Vertex attributes[4]{};
    std::size_t commands[4]{}, vertices[4]{};
    int next[4]{};
    compare([&](int version) {
        const auto prepare = version ? Particle_PrepareRender : BeforeParticle_PrepareRender;
        const auto render = version ? Particle_RenderAll : BeforeParticle_RenderAll;
        const auto invalidate = version ? Particle_InvalidateRender : BeforeParticle_InvalidateRender;
        auto draw = [&](int frame) {
            render();
            BufferedDraw::Flush();
            const auto last = BufferedDraw::CaptureAttributes();
            if (!version) {
                std::memcpy(before[frame], Effects, sizeof(Effects));
                attributes[frame] = last;
                commands[frame] = capture->commands.size();
                vertices[frame] = capture->vertices.size();
                next[frame] = std::rand();
            } else {
                assert(!std::memcmp(before[frame], Effects, sizeof(Effects)));
                assert(!std::memcmp(&attributes[frame], &last, sizeof(last)));
                assert(commands[frame] == capture->commands.size());
                assert(vertices[frame] == capture->vertices.size());
                assert(next[frame] == std::rand());
            }
        };
        fillDispatch(count, every, seed);
        prepare();
        draw(0);
        for (int i = 0; i < count; ++i) {
            auto& o = Effects[i * kEffectPoolSize / count];
            switch (i % 7) {
            case 0: invalidate(&o); break;       // same identity, new object
            case 1: o.Live = 0; break;
            case 2: o.Visible = 0; break;
            case 3: o.Type ^= 1; break;
            case 4: ++o.SubType; break;
            default: o.Position[0] += 71.f; break;
            }
        }
        draw(1);
        fillDispatch(count, every, seed); // regain visibility and restore type
        draw(2);
        prepare();
        fillDispatch(count / 2, every, seed + 1);
        prepare();
        draw(3);
    });
    if (every <= 0 && count) {
        const auto& commands = traces[0].commands;
        assert(!commands.empty() && std::all_of(commands.begin(), commands.end(), [](int c) { return c == 0; }));
    }
}

// CPU per simulation step including its 1 or 3 draws. Both dispatchers call
// identical current terrain code. "every" is the fraction 1/N issuing decals,
// with zero for mixed and -1 for uniform blend-only effects.
static void measureDispatch(int count, int every, int draws)
{
    constexpr int rounds = 15;
    const int decals = every > 0 ? (count + every - 1) / every : 0;
    const int repeats = 1 + 1500 / ((1 + count / 100 + decals * 3) * draws);
    for (int round = -1; round < rounds; ++round) {
        double times[2]{};
        for (int i = 0; i < 4; ++i) {
            const int side = (i + i / 2 + round + 1) % 2;
            const auto prepare = side ? Particle_PrepareRender : BeforeParticle_PrepareRender;
            const auto render = side ? Particle_RenderAll : BeforeParticle_RenderAll;
            fillDispatch(count, every, 701 + round);
            texture = 0;
            const auto start = std::clock();
            for (int n = 0; n < repeats; ++n) {
                // Keep the animated lightning footprint fixed across repeats.
                if (every > 0) {
                    for (int k = every; k < count; k += every * 4)
                        Effects[k * kEffectPoolSize / count].Scale = 1.5f;
                }
                prepare();
                for (int j = 0; j < draws; ++j) {
                    render();
                    BufferedDraw::Flush();
                }
            }
            times[side] += 1.e6 * (std::clock() - start) / CLOCKS_PER_SEC / (2 * repeats);
        }
        if (round >= 0) std::printf("dispatch %d %d %d %d %.4f %.4f\n",
                                   count, every, draws, round, times[0], times[1]);
    }
    std::fflush(stdout);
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

static std::size_t fuzzDraws{}, fuzzPreps{}, fuzzInvalidations{}, fuzzCommands{};
static void exerciseTimeline(unsigned seed)
{
    constexpr int rounds = 24;
    static OBJECT before[rounds][kEffectPoolSize];
    Vertex attributes[rounds]{};
    std::size_t commands[rounds]{}, vertices[rounds]{};
    int next[rounds]{};
    compare([&](int version) {
        const auto prepare = version ? Particle_PrepareRender : BeforeParticle_PrepareRender;
        const auto render = version ? Particle_RenderAll : BeforeParticle_RenderAll;
        const auto invalidate = version ? Particle_InvalidateRender : BeforeParticle_InvalidateRender;
        std::mt19937 rng(seed);
        fillDispatch(kEffectPoolSize, 64, seed);
        for (int i = 0; i < kEffectPoolSize; ++i) {
            auto& o = Effects[i];
            o.Live = i % 5 != 1;
            o.Visible = i % 6 != 2;
        }
        for (int step = 0; step < rounds; ++step) {
            // Include repeated non-drawing simulation steps and repeated
            // draws, and transitions to a completely different scene.
            if (step == 12) std::memset(Effects, 0, sizeof(Effects));
            if (step == 14) fillDispatch(kEffectPoolSize, 64, seed + 1);
            const int ticks = step == 0 ? 1 : step % 6 == 2 ? 3 : step % 3 ? 0 : 1;
            for (int tick = 0; tick < ticks; ++tick) {
                prepare();
                if (!version) ++fuzzPreps;
            }
            if (step == 0) {
                // Hidden at sampling then visible. Valid at sampling then
                // hidden until a later render. Reuse before the first draw.
                Effects[1].Live = 1;
                Effects[2].Visible = 1;
                Effects[0].Visible = 0;
                invalidate(&Effects[64]);
                invalidate(&Effects[64]);
            } else if (step == 1) {
                Effects[0].Visible = 1;
            }
            constexpr short types[]{1191, 1200, 1264, 1265, 0, 1190, 1201, 1263, 32767, -32768, -1};
            const int mutations = 1 + int(rng() % 80);
            for (int i = 0; i < mutations; ++i) {
                const int index = rng() % kEffectPoolSize;
                auto& o = Effects[index];
                switch (rng() % 11) {
                case 0: o.Live = !o.Live; break;
                case 1: o.Visible = !o.Visible; break;
                case 2: o.Visible = 1; o.Live = 1; break;
                case 3: case 4: o.Type = types[rng() % std::size(types)]; break;
                case 5:
                    invalidate(&o);
                    if (!version) ++fuzzInvalidations;
                    break;
                case 6: o.SubType = int(rng() % 10) - 3; break;
                case 7: o.Angle[2] += float(int(rng() % 720) - 360); break;
                case 8: o.Position[1] += float(int(rng() % 390) - 290); break;
                case 9: o.LifeTime = 1 + int(rng() % 20); break;
                case 10: o.Scale = float(rng() % 300) / 100.f; break;
                }
            }
            if (step % 7 != 3) {
                render();
                if (!version) ++fuzzDraws;
            }
            BufferedDraw::Flush();
            const auto last = BufferedDraw::CaptureAttributes();
            if (!version) {
                std::memcpy(before[step], Effects, sizeof(Effects));
                attributes[step] = last;
                commands[step] = capture->commands.size();
                vertices[step] = capture->vertices.size();
                next[step] = std::rand();
            } else {
                assert(!std::memcmp(before[step], Effects, sizeof(Effects)));
                assert(!std::memcmp(&attributes[step], &last, sizeof(last)));
                assert(commands[step] == capture->commands.size());
                assert(vertices[step] == capture->vertices.size());
                assert(next[step] == std::rand());
            }
        }
        if (!version) fuzzCommands += capture->commands.size();
    });
}

int main(int argc, char** argv)
{
    std::mt19937 rng(729);
    for (float& h : TowerGrid::floor.height) h = (int(rng() % 1000) - 500) * .125f;
    for (float& c : TowerGrid::floor.light) c = (int(rng() % 100) - 20) * .025f;
    if (argc > 1 && std::strcmp(argv[1], "--dispatch-bench") == 0) {
        ready = true;
        for (int draws : {1, 3}) {
            for (int slots : {0, 32, 256, kEffectPoolSize}) measureDispatch(slots, 0, draws);
            for (int slots : {32, 256, kEffectPoolSize}) measureDispatch(slots, 32, draws);
            measureDispatch(64, 1, draws);
            measureDispatch(kEffectPoolSize, -1, draws);
        }
        return 0;
    }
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
    // A cold draw cannot invent a sample. Exercise order changes, stale
    // generations, missed renders and repeated draws with no intervening tick.
    compare([](int version) {
        populate(16, 1200, 42);
        (version ? Particle_RenderAll : BeforeParticle_RenderAll)();
    });
    assert(traces[0].commands.empty());
    for (int slots : {0, 1, 17, 64, 255, kEffectPoolSize, 3})
        for (int every : {0, 32, 5, -1}) exerciseSamples(slots, every, rng());
    for (int kind : {0, 1191, 1200, 1264, 1265})
        for (int n : {8, 64, kEffectPoolSize}) dispatch(n, kind, rng());
    std::printf("PASS 1027 tiles, 2048 decals, 15 particle passes, cold draw, 28 sampling scenarios, %zu submitted vertices, state and RNG\n",
                checkedVertices);
    const auto firstVertices = checkedVertices;
    const unsigned timelines = argc == 3 && !std::strcmp(argv[1], "--timelines")
        ? static_cast<unsigned>(std::strtoul(argv[2], nullptr, 10)) : 180;
    for (unsigned i = 0; i < timelines; ++i) exerciseTimeline(i + 4229);
    std::printf("PASS timelines=%u draws=%zu prepares=%zu random_invalidations=%zu commands=%zu vertices=%zu\n",
                timelines, fuzzDraws, fuzzPreps, fuzzInvalidations, fuzzCommands, checkedVertices - firstVertices);
    if (argc > 1 && !std::strcmp(argv[1], "--bench")) {
        for (int kind : {1191, 1200, 1264, 1265}) benchmark(64, kind);
        for (int count : {8, 64, kEffectPoolSize}) benchmark(count, 0);
    }
}
