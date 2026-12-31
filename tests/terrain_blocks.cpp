// Exercise the actual block walker, frustum and RenderTerrainTile. Record every
// face at the draw boundary, every picking input, and the final 12-float scratch.
#include "stdafx.h"
#include "game/terrain/TowerGrid.h"
#include "render/BufferedDraw.h"
#include "render/camera/DrawDistance.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>

int SceneFlag = 5;
char CameraTopViewEnabled;
DWORD FrustrumBoundMinX_1, FrustrumBoundMaxX_1, FrustrumBoundMinY_1, FrustrumBoundMaxY_1;
DWORD EditFlag = 5, SelectFlag, SelectXF, SelectYF, SelectWall;
DWORD CameraRayOriginX_arr[3], DAT_083a4110_arr[3];
DWORD& CameraRayOriginX = CameraRayOriginX_arr[0];
DWORD& DAT_083a4110 = DAT_083a4110_arr[0];
float FrustrumX[4], FrustrumY[4], g_TilePickBuf[12];
namespace TowerGrid { Surface floor{}; }
namespace BufferedDraw {
Stream stream;
void Begin(Primitive) {}
void End() {}
void NativeColor(float, float, float, float) {}
void NativeVertex(float, float, float) {}
}
void GL_ResetState() {}
void GL_SetBlendSrcOver(char) {}
void GL_SetAlphaTest(char) {}
void GL_DisableDepthTest() {}
void Triangle_ComputeNormal(float*, float*, float*, float*) {}
unsigned CollisionDetectLineToFace(float*, float*, int, float*, float*, float*, float*, float*, char)
{
    return int(g_TilePickBuf[0] + g_TilePickBuf[1]) % 17 == 0;
}
void BeforeFrustum(bool);
void BeforeBlock(float, float, int, int, bool);

struct Trace {
    int tests = 0, tiles = 0;
    std::vector<std::array<float,17>> faces;
    std::vector<std::array<int,5>> picks;
    std::array<float,12> scratch;
    std::array<DWORD,3> selection;
};
static Trace* trace;
void RenderTerrainFace(float x, float y, int ix, int iy, float lod)
{
    auto& face = trace->faces.emplace_back();
    face = {x,y,float(ix),float(iy),lod};
    std::copy_n(g_TilePickBuf, 12, face.begin()+5);
}
unsigned short CountVisible(float x, float y, float z)
{
    ++trace->tests;
    return TestFrustrum2D(x,y,z);
}
int CountTile(int x, int y, int ix, int iy, float lod, int stride, int picking)
{
    ++trace->tiles;
    if (picking) trace->picks.push_back({x,y,ix,iy,stride});
    return RenderTerrainTile(x,y,ix,iy,lod,stride,picking);
}

static Trace Run(bool old, bool picking, bool block)
{
    Trace result;
    trace = &result;
    SelectFlag = SelectXF = SelectYF = 0;
    std::fill_n(g_TilePickBuf, 12, -777.f);
    if (block) {
        int x = FrustrumBoundMinX_1, y = FrustrumBoundMinY_1;
        (old ? BeforeBlock : RenderTerrainBlock)(float(x),float(y),x,y,picking);
    } else {
        (old ? BeforeFrustum : RenderTerrainFrustrum)(picking);
    }
    std::copy_n(g_TilePickBuf, 12, result.scratch.begin());
    result.selection = {SelectFlag, SelectXF, SelectYF};
    return result;
}

int main()
{
    std::mt19937 rng(97);
    for (int i = 0; i < TowerGrid::Count; ++i) {
        TowerGrid::floor.height[i] = float(rng() % 256) * 1.5f;
        TowerGrid::floor.wall[i] = rng() % 5 ? 0 : LiteMaps::Blocked;
    }
    unsigned tests[2]{}, tiles[2]{}, faces = 0, picks = 0;
    for (int i = 0; i < 1024; ++i) {
        const bool block = i >= 512;
        unsigned x = rng() % 252, y = rng() % 252;
        unsigned w = block ? 4 : 4 + (rng() % 94), h = block ? 4 : 4 + (rng() % 92);
        // Half of the complete views are centred on legal LT1 positions.
        if (i < 256) {
            x = 162 + rng() % 86 - w/2;
            y = std::max(0, 1 + int(rng() % 138) - int(h/2));
        }
        if (i == 0) { x = 128; y = 120; w = h = 64; }
        if (i == 1) { x = 251; y = 148; w = 4; h = 24; }
        if (i == 2) { x = 140; y = 116; w = h = 48; }
        if (i == 3) { x = 180; y = 60; w = h = 40; }
        FrustrumBoundMinX_1 = x;
        FrustrumBoundMaxX_1 = std::min(251u, x + w - 4);
        FrustrumBoundMinY_1 = y;
        FrustrumBoundMaxY_1 = std::min(251u, y + h - 4);
        CameraTopViewEnabled = i % 13 == 0;
        SceneFlag = (i % 19) ? 5 : 4;
        DrawDistance::Set((x+w/2)*100.f, (y+h/2)*100.f, i%3 ? 1200.f : 0.f);
        // Clockwise footprint, including clipped, empty and skewed views.
        float a = x + int(rng()%7) * .5f, b = y + int(rng()%7) * .5f;
        FrustrumX[0] = a; FrustrumX[1] = a+w;
        FrustrumX[2] = a+w-1; FrustrumX[3] = a-1;
        FrustrumY[0] = FrustrumY[1] = b+h;
        FrustrumY[2] = FrustrumY[3] = b;
        if (i == 2 || i == 3) {
            FrustrumX[0] = FrustrumX[3] = x;
            FrustrumX[1] = FrustrumX[2] = x+w;
            FrustrumY[0] = FrustrumY[1] = y+h;
            FrustrumY[2] = FrustrumY[3] = y;
        }
        for (bool picking : {false, true}) {
            auto ref = Run(true, picking, block);
            auto now = Run(false, picking, block);
            if (ref.faces != now.faces || ref.picks != now.picks || ref.scratch != now.scratch ||
                ref.selection != now.selection || ref.tiles < now.tiles || ref.tests < now.tests ||
                (picking && (ref.tiles != now.tiles || ref.tests != now.tests))) {
                std::fprintf(stderr, "Mismatch in view %d, picking=%d\n", i, picking);
                return 1;
            }
            if (!picking) {
                if (i == 2 || i == 3)
                    std::printf("Window (%u,%u) %ux%u: %d -> %d tile calls\n", x,y,w,h,ref.tiles,now.tiles);
                tests[0] += ref.tests; tests[1] += now.tests;
                tiles[0] += ref.tiles; tiles[1] += now.tiles;
                faces += now.faces.size();
            } else picks += now.picks.size();
        }
    }
    std::printf("1024 cases: %u faces, %u picks matched. Draw tests %u -> %u, tile calls %u -> %u\n",
                faces, picks, tests[0], tests[1], tiles[0], tiles[1]);
    return !faces || !picks || tests[0] <= tests[1] || tiles[0] <= tiles[1];
}
