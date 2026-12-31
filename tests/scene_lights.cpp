// Exercise both complete Gfx light pools. Only the device boundary and time are faked.
#include "BeforeGfx.h"
#include "render/Gfx.h"
#include "render/BufferedDraw.h"
#include "render/RenderBackend.h"
#include "rhi/GfxDevice.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>

namespace {
using Packet = std::array<float, 5 + 64 * 8>;
static_assert(sizeof(Packet) == 517 * sizeof(float));
Packet output;
int calls, checked, sent;
bool supported = true;
std::int64_t nowNs = 0;
int owners[256];
}

// Redirect only the library clock used by Gfx::Seconds(), including its start.
std::chrono::steady_clock::time_point testTime() asm("__wrap_" CLOCK_SYMBOL);
std::chrono::steady_clock::time_point testTime()
{
    return std::chrono::steady_clock::time_point(std::chrono::nanoseconds(nowNs));
}
namespace RenderBackend { Kind active = Kind::WebGPU; }
namespace BufferedDraw { void Flush(const Vertex*) {} }
namespace GfxDevice {
bool SupportsShadowMaps() { return supported; }
void ShadowScene(bool, const float*, float) {}
void Lighting(const float* params)
{
    ++calls;
    std::memcpy(output.data(), params, sizeof(output));
}
}

namespace {
template<class T>
T scene(float x, float y, bool enabled = true, float z = 0.f)
{
    return T{enabled, .81f, .73f, 1.5f, .65f, .7f, {x, y, z}};
}

// -1 expects no device call. All 517 floats include the unused slots and
// each light's padding, so changing the order of equidistant lights fails.
void check(int count, float x = 0.f, float y = 0.f, bool enabled = true, float z = 0.f)
{
    calls = 0;
    BeforeGfx::Lighting(scene<BeforeGfx::SceneLight>(x, y, enabled, z));
    assert(calls == (count >= 0));
    const Packet before = output;
    calls = 0;
    output.fill(-123.f);
    Gfx::Lighting(scene<Gfx::SceneLight>(x, y, enabled, z));
    assert(calls == (count >= 0));
    ++checked;
    if (!calls) return;
    ++sent;
    assert(output[0] == std::min(count, 64));
    assert(!std::memcmp(before.data(), output.data(), sizeof(output)));
}

void begin(bool enabled)
{
    float focus[3]{};
    BeforeGfx::SetSceneEffects(enabled);
    Gfx::SetSceneEffects(enabled);
    BeforeGfx::BeginShadowScene(focus);
    Gfx::BeginShadowScene(focus);
}
void end()
{
    BeforeGfx::EndShadowScene();
    Gfx::EndShadowScene();
}
void tick()
{
    BeforeGfx::BeginLightTick();
    Gfx::BeginLightTick();
}
void clearPool()
{
    tick();
    tick();
}

struct Lamp {
    float p[3], rgb[3], radius;
};
Lamp lamp(int i, bool tied = false)
{
    const float x = tied ? (i % 2 ? 100.f : -100.f) : ((i * 94 + 71) % 167 - 80) * 47.03125f;
    const float y = tied ? 0.f : ((i * 157 + 63) % 169 - 90) * 42.125f;
    return {{x, y, float(i)}, {.32f, .66f, .045f * (i % 37)}, 23.f + i};
}
void source(int i, const Lamp& l, bool burst = false)
{
    BeforeGfx::SourceLight(owners + i, burst ? BeforeGfx::LightKind::BuffBurst : BeforeGfx::LightKind::BuffAura,
                           l.p, l.rgb, l.radius);
    Gfx::SourceLight(owners + i, burst ? Gfx::LightKind::BuffBurst : Gfx::LightKind::BuffAura,
                     l.p, l.rgb, l.radius);
}
void dynamic(const Lamp& l)
{
    BeforeGfx::DynamicLight(l.p, l.rgb, l.radius);
    Gfx::DynamicLight(l.p, l.rgb, l.radius);
}

void regression()
{
    check(-1);
    begin(false);
    check(-1);
    RenderBackend::active = RenderBackend::Kind::OpenGL;
    begin(true);
    source(0, lamp(0));
    check(-1);
    RenderBackend::active = RenderBackend::Kind::WebGPU;
    supported = false;
    begin(true);
    source(1, lamp(1));
    check(-1);
    supported = true;
    begin(true);
    check(0);

    source(0, lamp(0));
    nowNs = 250000000;
    check(1);
    ++nowNs;
    check(0);

    // Exact owner following, smoothing, independent kinds and small lights.
    source(0, {{1, 2, 3}, {1, 0, 0}, 10});
    tick();
    check(0);
    nowNs += 40000000;
    source(0, {{10, 11, 12}, {0, 1, 0}, 20});
    check(1);
    assert(output[5] == 10 && output[8] == 30 && output[9] == .65f && output[10] == .35f);
    {
        BeforeGfx::SmallLightScope a;
        Gfx::SmallLightScope b;
        source(0, {{10, 11, 12}, {0, 1, 3}, 20}, true);
    }
    check(2);
    assert(output[16] == 20 && output[19] == 1);
    dynamic({{20, 20, 5}, {0, 1, 1}, 12});
    dynamic({{48, 36, 1}, {1, 0, 0}, 17});
    check(3);
    assert(output[21] == 34 && output[22] == 28);
    dynamic({{64, 28, 5}, {0, 1, 1}, 13});
    check(4);
    check(0, 0, 0, false);
    check(4);
    end();
    check(-1);
    begin(true);
    check(4);

    // Distinct stamps force the oldest slots to be replaced. Expire the
    // first 33 remaining entries while leaving >64 in the compacted pool.
    clearPool();
    for (int i = 0; i < 144; ++i) {
        nowNs += 1000000;
        source(i, {{float(i % 128) * 40, 0, float(i)}, {1, 0, 0}, 12});
    }
    check(128);
    for (int i = 0; i < 16; ++i) assert(output[7 + i * 8] == 128 + i);
    nowNs += 155500000;
    check(95);
    assert(output[7 + 16 * 8] == 49);
    nowNs += 250000000;
    check(0);

    for (int count : {0, 1, 32, 63, 64, 65, 96, 127, 128, 156}) {
        for (bool tied : {false, true}) {
            clearPool();
            for (int i = 0; i < count; ++i) source(i, lamp(i, tied));
            check(count);
            check(count, 0, 0, true, 123456.f);
            check(0, 0, 0, false);
            for (int f = 0; f < 64; ++f)
                check(count, (f - 32) * 72.0625f, (f % 13 - 6) * 91.125f);
        }
    }

    // Rounded equal and near-equal distances around the selection cutoff.
    clearPool();
    for (int i = 0; i < 128; ++i) {
        const float x = i % 3 ? 100.f : std::nextafter(100.f, 101.f);
        const float y = i % 4 ? 60.f : std::nextafter(60.f, 0.f);
        source(i, {{x, y, float(i)}, {1, 0, 1}, 3});
    }
    for (int i = 0; i < 64; ++i) check(128, (i - 32) * .01f, (i % 5 - 2) * .01f);

    // At most 128 entries survive for smoothing, only the current tick is
    // eligible. Every possible live count, scattered across non-dense slots.
    for (int count = 0; count <= 128; ++count) {
        clearPool();
        for (int i = 0; i < 128; ++i) source(i, lamp(i));
        tick();
        nowNs += 40000000;
        for (int n = 0; n < count; ++n) {
            const int id = (n * 17 + 37) % 128;
            auto l = lamp(id);
            l.p[0] = std::nextafter(l.p[0], 0.f);
            source(id, l);
        }
        for (int f = 0; f < 32; ++f)
            check(count, f * 4.125f, (f - 12) * -50.3125f);
        tick();
        check(0);
    }
    end();
    check(-1);
    std::printf("PASS %d scenes, %d complete 517-float packets, order and padding\n", checked, sent);
}

template<class T>
std::array<T, 128> poses(bool fixed)
{
    std::array<T, 128> a;
    for (int i = 0; i < 128; ++i)
        a[i] = scene<T>(fixed ? 0.f : ((i * 7) % 59 - 28) * 83.125f,
                        fixed ? 0.f : ((i * 11) % 37 - 17) * 139.75f);
    return a;
}

void benchmark(int count, bool fixed, bool full = false)
{
    clearPool();
    std::array<Lamp, 128> input;
    for (int i = 0; i < count; ++i) {
        input[i] = lamp(i);
        if (full && !(i % 2)) dynamic(input[i]);
        else source(i, input[i]);
    }
    check(count);
    const auto old = poses<BeforeGfx::SceneLight>(fixed);
    const auto cur = poses<Gfx::SceneLight>(fixed);
    // Short, interleaved blocks. Each pair starts at the same camera pose.
    constexpr int rounds = 19, blocks = 32;
    const int reps = full ? (count <= 64 ? 12 : 6) : (count < 32 ? 1024 : count <= 64 ? 256 : 16);
    auto measure = [&](bool current, int offset) {
        const auto start = std::clock();
        auto run = [&](const auto& views, auto next, auto owned, auto terrain, auto kind, auto draw) {
            for (int i = 0; i < reps; ++i) {
                if (full) {
                    // A 40 ms simulation step with both owner and positional lights.
                    nowNs += 40000000;
                    next();
                    for (int j = 0; j < count; ++j) {
                        const auto& l = input[j];
                        if (j % 2) owned(owners + j, kind, l.p, l.rgb, l.radius);
                        else terrain(l.p, l.rgb, l.radius);
                    }
                }
                draw(views[(offset + i) & 127]);
            }
        };
        if (current)
            run(cur, Gfx::BeginLightTick, Gfx::SourceLight, Gfx::DynamicLight,
                Gfx::LightKind::BuffAura, Gfx::Lighting);
        else
            run(old, BeforeGfx::BeginLightTick, BeforeGfx::SourceLight, BeforeGfx::DynamicLight,
                BeforeGfx::LightKind::BuffAura, BeforeGfx::Lighting);
        return (std::clock() - start) * 1.e9 / CLOCKS_PER_SEC / reps;
    };
    std::array<double, rounds> a{}, b{}, changes{};
    const char* kind = full ? "full" : fixed ? "fixed" : "moving";
    for (int round = -1; round < rounds; ++round) {
        std::array<double, blocks> baseline{}, current{};
        for (int n = 0; n < blocks; ++n) {
            const int offset = (round + n + 1) * 13;
            Packet saved;
            const auto origin = nowNs;
            for (int i : {0, 1}) {
                nowNs = origin;
                const bool candidate = (round + n + i + 1) % 2;
                (candidate ? current : baseline)[n] = measure(candidate, offset);
                assert(output[0] == std::min(count, 64));
                if (!i) saved = output;
                else assert(!std::memcmp(output.data(), saved.data(), sizeof(Packet)));
            }
        }
        if (round < 0) continue;
        std::array<double, blocks> delta{};
        for (int n = 0; n < blocks; ++n)
            delta[n] = 100 * (current[n] / baseline[n] - 1);
        auto median = [](auto& samples) {
            std::sort(samples.begin(), samples.end());
            return (samples[blocks / 2 - 1] + samples[blocks / 2]) * .5;
        };
        a[round] = median(baseline);
        b[round] = median(current);
        changes[round] = median(delta);
        std::printf("pair %s %d %d %.3f %.3f %+.3f\n", kind, count, round,
                    a[round], b[round], changes[round]);
    }
    for (auto* samples : {&a, &b, &changes}) std::sort(samples->begin(), samples->end());
    std::printf("%s %d lights median CPU ns/pass %.2f -> %.2f, paired %+.2f%%\n",
                kind, count, a[rounds/2], b[rounds/2], changes[rounds/2]);
    std::fflush(stdout);
}
}

int main(int argc, char**)
{
    regression();
    if (argc > 1) {
        begin(true);
        for (int n : {0, 1, 32, 64, 65, 96, 128}) benchmark(n, false);
        for (int n : {64, 65, 96, 128}) benchmark(n, true);
        for (int n : {32, 64, 65, 96, 128}) benchmark(n, false, true);
        end();
    }
}
