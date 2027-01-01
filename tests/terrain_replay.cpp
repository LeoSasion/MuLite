// Deterministic CPU light grid replay. Uses production sources and a synthetic floor.
// The settings setters skip config I/O. Capture GPU-facing light calls at the boundary.
#include "stdafx.h"
#include "app/config/UserSettings.h"
#include "game/terrain/TowerFloor.h"
#include "game/terrain/TowerGrid.h"
#include "render/terrain/TerrainDraw.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <vector>
#include <random>

float FloatZero = 0, WorldTime = 0;
int SceneFlag = 5;
DWORD ActiveTerrain = 1;
DWORD FrustrumBoundMinX_1, FrustrumBoundMinY_1, FrustrumBoundMaxX_1, FrustrumBoundMaxY_1;
CUserSettings gUserSettings;
void CUserSettings::SetDynamicLights(int value) { m_DynamicLights = value; }
void CUserSettings::SetAntilag(eAntilag option, bool value) { m_Antilag[option] = value; }
using Event = std::array<float, 7>;
static std::vector<Event> events;
static bool supports;
namespace Gfx {
bool SceneEffectsSupported() { return supports; }
void DynamicLight(const float p[3], const float c[3], float radius)
{
    events.push_back({p[0], p[1], p[2], c[0], c[1], c[2], radius});
}
}

static TowerFloor::Data installed;

static void ReadFloor(const char* path)
{
    auto* file = std::fopen(path, "rb");
    if (!file || !TowerFloor::Read(file, installed) || std::fclose(file)) std::abort();
}

static void Reload(int variant)
{
    if (!installed.tiles.empty()) {
        auto data = installed;
        // Installed floor, level surface, then steep slopes including 0 and 255.
        std::mt19937 rng(890);
        if (variant) for (auto& tile : data.tiles)
            tile.height = variant == 1 ? 0 : static_cast<unsigned char>(rng());
        TowerGrid::Load(data);
        Tower::ready = true;
        return;
    }
    TowerFloor::Data data;
    data.tiles.resize(TowerFloor::TileCount);
    for (int i = 0; i < TowerFloor::TileCount; ++i) {
        auto& tile = data.tiles[i];
        int x = i % TowerFloor::Width, y = i / TowerFloor::Width;
        tile.height = (x + y * 3 + variant) % 43;
        for (int c = 0; c < 3; ++c)
            tile.rgb[c] = 35 + (x * (c + 1) + y * (3 - c) + 37 * variant) % 137;
    }
    TowerGrid::Load(data);
    Tower::ready = true;
}

struct Bounds { int x, y, maxX, maxY; };
static void SetBounds(Bounds b)
{
    FrustrumBoundMinX_1 = b.x;
    FrustrumBoundMinY_1 = b.y;
    FrustrumBoundMaxX_1 = b.maxX;
    FrustrumBoundMaxY_1 = b.maxY;
}
static void Write(FILE* f, const void* data, size_t n)
{
    if (n && std::fwrite(data, 1, n, f) != n) std::abort();
}
static void Picture(int frame)
{
    char name[48];
    std::snprintf(name, sizeof(name), "light-%03d.ppm", frame);
    auto* f = std::fopen(name, "wb");
    if (!f) std::abort();
    constexpr int scale = 3;
    std::fprintf(f, "P6\n%d %d\n255\n", TowerGrid::Width*scale, TowerGrid::Height*scale);
    for (int y = 0; y < TowerGrid::Height*scale; ++y)
        for (int x = 0; x < TowerGrid::Width*scale; ++x) {
            float pixel[3];
            RequestTerrainLight((TowerGrid::Left + (x + .5f) / scale) * 100.f,
                                (y + .5f) / scale * 100.f, pixel);
            for (float value : pixel) {
                if (!std::isfinite(value)) std::abort();
                std::fputc(int(std::clamp(value, 0.f, 1.f) * 255 + .5f), f);
            }
        }
    if (std::fclose(f)) std::abort();
}
static void Replay()
{
    auto* trace = std::fopen("terrain.bin", "wb");
    if (!trace) std::abort();
    constexpr Bounds view[] = {{176,44,224,104}, {180,44,228,104}, {208,96,251,148},
                               {144,0,180,44}, {0,0,120,100}, {148,0,251,148},
                               {208,96,204,88}, {180,44,228,104}};
    constexpr float colors[][3] = {{1.4f,.55f,.02f}, {-.7f,.1f,-1.2f}, {.1f,.35f,1.5f},
                                   {.001f,.002f,.003f}, {.2f,-.8f,.1f}, {0,0,0}};
    constexpr float edges[][2] = {{147.7f,.3f}, {254.3f,150.7f}, {-2.5f,4.3f}, {191.8f,255.75f},
                                  {204.1f,-.9f}, {256.2f,100.25f}, {228.1f,106.75f}, {300,300}};
    unsigned total = 0;
    for (int t = 0; t < 192; ++t) {
        if (t % 64 == 0) {
            Reload(t / 64);
            if (!installed.tiles.empty()) {
                const auto& grid = TowerGrid::floor;
                Write(trace, grid.height, sizeof(grid.height));
                Write(trace, grid.wall, sizeof(grid.wall));
                Write(trace, grid.base, sizeof(grid.base));
                Write(trace, grid.overlay, sizeof(grid.overlay));
                Write(trace, grid.alpha, sizeof(grid.alpha));
                Write(trace, grid.ambient, sizeof(grid.ambient));
            }
        }
        int k = t % 64;
        SetBounds(view[k / 8]);
        WorldTime = float(719520 + 40*t);
        SceneFlag = k == 17 ? 3 : 5;
        ActiveTerrain = k != 18;
        supports = t >= 64;
        gUserSettings.SetDynamicLights(t / 64);
        gUserSettings.SetAntilag(ANTILAG_SKILLS, k == 42);
        events.clear();
        TerrainDraw::UpdateFrame();
        Write(trace, TowerGrid::floor.light, sizeof(TowerGrid::floor.light));
        Write(trace, TerrainDraw::flowByColumn, sizeof(TerrainDraw::flowByColumn));
        if (k % 8 < 6) {
            // Within-tile drift, then overlapping positive, negative and almost-black colors.
            for (int i = 0; i < (k < 32 ? 6 : 64); ++i) {
                const float x = (200 + (i * 7 % 29) + .125f * (k % 8)) * 100.f;
                const float y = (73 + (i * 5 % 23) + .25f * (k % 4)) * 100.f;
                AddTerrainLight(x, y, colors[i % 6], i % 6 + 1);
            }
            for (int i = 0; i < 8; ++i)
                AddTerrainLight(edges[i][0] * 100.f, edges[i][1] * 100.f, colors[(i+k)%6], 4);
            AddTerrainLight(20200, 7500, colors[0], 0);
            AddTerrainLight(20200, 7500, colors[0], -1);
        }
        Write(trace, TowerGrid::floor.light, sizeof(TowerGrid::floor.light));
        const std::uint32_t n = events.size();
        Write(trace, &n, sizeof(n));
        Write(trace, events.data(), n * sizeof(Event));
        total += n;
        for (int i = 0; i < 512; ++i) {
            float rgb[3];
            RequestTerrainLight((146 + i * 37 % 111) * 100.f + 37.f,
                                (i * 11 % 155) * 100.f - 29.f, rgb);
            Write(trace, rgb, sizeof(rgb));
        }
        if (k == 3 || k == 7 || k == 24 || k == 45 || k == 54 || k == 60) Picture(t);
    }
    std::printf("192 ticks, 384 RGB grids, 192 flow tables, 98304 samples, %u dynamic submissions, 18 images\n", total);
    if (std::fclose(trace)) std::abort();
}

static void Benchmark(Bounds b, int lights)
{
    Reload(0);
    SetBounds(b);
    SceneFlag = 5;
    ActiveTerrain = 1;
    supports = false;
    gUserSettings.SetAntilag(ANTILAG_SKILLS, false);
    constexpr float color[] = {.7f,.4f,.2f};
    const int ticks = lights > 8 ? 512 : 2048;
    for (int round = 0; round < 2; ++round) {
        auto start = std::clock();
        for (int t = 0; t < ticks; ++t) {
            WorldTime = 40.f * t;
            TerrainDraw::UpdateFrame();
            for (int i = 0; i < lights; ++i)
                AddTerrainLight(18600 + (i * 7 % 29) * 100 + 11 * (t % 8),
                                6100 + (i * 5 % 29) * 100 + 13 * (t % 7), color, 3);
        }
        auto elapsed = std::clock() - start;
        if (round) {
            const int width = b.maxX + 4 - b.x, height = b.maxY + 4 - b.y;
            std::printf("%dx%d-%d %.1f\n", width, height, lights, 1e9 * elapsed / CLOCKS_PER_SEC / ticks);
        }
    }
}
int main(int argc, char** argv)
{
    if (argc == 1) Replay();
    else if (argc == 3 && std::strcmp(argv[1], "--floor") == 0) {
        ReadFloor(argv[2]);
        Replay();
    } else if (argc == 3 && std::strcmp(argv[1], "--bench-floor") == 0) {
        ReadFloor(argv[2]);
        for (int i = 0; i < 16; ++i) TowerGrid::Load(installed);
        const auto start = std::clock();
        for (int i = 0; i < 512; ++i) TowerGrid::Load(installed);
        std::printf("load %.3f\n", 1.e6 * (std::clock() - start) / CLOCKS_PER_SEC / 512);
    } else if (argc == 2 && std::strcmp(argv[1], "--bench") == 0) {
        for (Bounds b : {Bounds{180,56,216,92}, Bounds{168,44,228,104}, Bounds{148,0,248,148}})
            for (int lights : {0,1,8,64}) Benchmark(b, lights);
    } else return 2;
}
