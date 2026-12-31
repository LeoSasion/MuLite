// Fixed LT1 light inputs. Scene settings, GPU submission and height are stubs.
#include "game/terrain/TowerGrid.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <random>
#include <utility>

namespace TowerGrid { Surface floor{}; }
int SceneFlag = 5;
bool ActiveTerrain = true;
constexpr int ANTILAG_SKILLS = 1;
struct Settings {
    bool disabled;
    int dynamic;
    bool GetAntilag(int) const { return disabled; }
    int GetDynamicLights() const { return dynamic; }
} gUserSettings{};
float RequestTerrainHeight(float x, float y) { return (x - y) * 0.01f; }
namespace Gfx {
bool supported;
std::array<float, 8> last;
bool SceneEffectsSupported() { return supported; }
void DynamicLight(const float* p, const float* rgb, float radius)
{
    last = {p[0], p[1], p[2], rgb[0], rgb[1], rgb[2], radius, last[7] + 1.f};
}
}

#define __cdecl
namespace Before {
#include "baseline.inc"
}
namespace After {
#include "current.inc"
}

static void Check(bool equal, const char* kind, int i)
{
    if (!equal) {
        std::fprintf(stderr, "Terrain light %s mismatch at %d\n", kind, i);
        std::exit(1);
    }
}

static float Uniform(std::mt19937& rng, float lo, float hi)
{
    return lo + (rng() >> 8) * (1.f / 16777216.f) * (hi - lo);
}

static void Compare()
{
    std::mt19937 rng(2027);
    auto& light = TowerGrid::floor.light;
    for (float& c : light) c = Uniform(rng, 0.f, 1.f);
    static float saved[TowerGrid::Count * 3], expected[TowerGrid::Count * 3];
    constexpr int count = 8192;
    for (int i = 0; i < count; ++i) {
        // Exercise both 8-bit seams, exact grid lines and off-grid props.
        constexpr float xs[]{-350.f, -25.f, 0.f, 14799.f, 14800.f, 20000.f, 25500.f, 25601.f};
        constexpr float ys[]{-255.f, -25.f, 0.f, 15000.f, 15100.f, 25601.f};
        const float x = i % 4 ? Uniform(rng, 14300.f, 26000.f) : xs[(i / 4) % 8];
        const float y = i % 3 ? Uniform(rng, -500.f, 15600.f) : ys[(i / 3) % 6];
        const int radius = i % 83 ? 1 + int(rng() % 8) : (i % 2 ? 0 : -1);
        float rgb[3]{};
        if (i % 13) for (auto& c : rgb) c = Uniform(rng, i % 2 ? -.7f : 0.f, 1.3f);
        Gfx::supported = (i % 5) < 3;
        gUserSettings = {i % 29 == 0, int(rng() % 3)};
        // Chain moving and overlapping lights. Check every cell after each call.
        std::memcpy(saved, light, sizeof(light));
        Gfx::last = {};
        Before::AddTerrainLight(x, y, rgb, radius);
        const auto submission = Gfx::last;
        std::memcpy(expected, light, sizeof(light));
        std::memcpy(light, saved, sizeof(light));
        Gfx::last = {};
        After::AddTerrainLight(x, y, rgb, radius);
        Check(!std::memcmp(expected, light, sizeof(light)), "grid", i);
        Check(Gfx::last == submission, "submission", i);
    }
    int samples = 0;
    auto sample = [&](float x, float y) {
        float a[3]{-3,-3,-3}, b[3]{-5,-5,-5};
        Before::RequestTerrainLight(x, y, a);
        After::RequestTerrainLight(x, y, b);
        Check(!std::memcmp(a, b, sizeof(a)), "sample", samples++);
    };
    for (int y = -1; y <= 255; ++y)
        for (int x = -1; x <= 255; ++x) {
            sample(x * 100.f, y * 100.f);
            sample(x * 100.f + 91.75f, y * 100.f + 12.5f);
        }
    SceneFlag = 0;
    sample(19100.f, 5800.f);
    SceneFlag = 5;
    ActiveTerrain = false;
    sample(19100.f, 5800.f);
    ActiveTerrain = true;
    std::printf("PASS %d accumulated light grids and GPU calls, %d RGB samples\n", count, samples);
}

static void Benchmark(int radius)
{
    struct Point { float x, y, rgb[3]; };
    std::mt19937 rng(890);
    std::array<Point, 512> points;
    for (auto& p : points) {
        p.x = Uniform(rng, 16500.f, 23900.f);
        p.y = Uniform(rng, 650.f, 13500.f);
        for (float& c : p.rgb) c = Uniform(rng, -.1f, .4f);
    }
    gUserSettings = {};
    Gfx::supported = false;
    const int repeat = radius ? 128 : 2048;
    auto measure = [&](auto add, auto sample) {
        float checksum = 0;
        auto& light = TowerGrid::floor.light;
        std::fill_n(light, TowerGrid::Count * 3, .25f);
        const auto start = std::clock();
        if (radius) {
            for (int n = 0; n < repeat; ++n)
                for (const auto& p : points) add(p.x, p.y, p.rgb, radius);
        } else {
            for (int n = 0; n < repeat; ++n)
                for (const auto& p : points) {
                    float rgb[3];
                    sample(p.x, p.y, rgb);
                    checksum += rgb[0] + rgb[1] + rgb[2];
                }
        }
        const auto elapsed = std::clock() - start;
        if (radius) for (float c : light) checksum += c;
        return std::make_pair(elapsed * 1e9 / CLOCKS_PER_SEC / (repeat * points.size()), checksum);
    };
    std::array<double, 11> a, b;
    for (int i = -1; i < int(a.size()); ++i) {
        std::pair<double, float> result[2];
        for (int j : {0, 1}) {
            const int k = (i + 1 + j) % 2;
            result[k] = k ? measure(After::AddTerrainLight, After::RequestTerrainLight)
                          : measure(Before::AddTerrainLight, Before::RequestTerrainLight);
        }
        Check(result[0].second == result[1].second, "benchmark checksum", i);
        if (i >= 0) {
            a[i] = result[0].first;
            b[i] = result[1].first;
        }
    }
    std::sort(a.begin(), a.end());
    std::sort(b.begin(), b.end());
    std::printf("%s range=%d median CPU ns/call %.2f -> %.2f\n", radius ? "add" : "sample", radius, a[5], b[5]);
}

int main(int argc, char** argv)
{
    Compare();
    if (argc == 2 && !std::strcmp(argv[1], "--bench"))
        for (int radius : {2, 3, 6, 0}) Benchmark(radius);
}
