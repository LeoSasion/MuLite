#include "stdafx.h"
#include "render/BufferedDraw.h"
#include "render/RenderState.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <ctime>
#include <random>

float Math_DegreesToRadians = 0.017453292f;
void BeforeRing(int, float*, unsigned, unsigned, unsigned, float, unsigned, float);
namespace RenderState {
static Fixed state;
const Fixed& Get() { return state; }
Fixed& Mutable() { return state; }
}

namespace {
using BufferedDraw::Vertex;
struct Capture {
    int texture;
    unsigned calls;
    Vertex vertices[48];
    float color[4], uv[4];
};
Capture capture;
bool record = true;
}
void GL_BindTextureSlot(int id) { BufferedDraw::Flush(); capture.texture=id; }
namespace BufferedDraw::Backend {
bool Initialize() { return true; }
void Submit(unsigned mode, const Vertex* data, size_t count)
{
    assert(mode==7 && count==48);
    ++capture.calls;
    if (record) std::memcpy(capture.vertices, data, sizeof(capture.vertices));
}
}

static unsigned bits(float value)
{
    unsigned result;
    std::memcpy(&result, &value, sizeof(value));
    return result;
}

static void compare(float angle, float v, float shade, float* center, float height)
{
    Capture old;
    for (const auto draw : {BeforeRing, Effect_DrawRing}) {
        capture={};
        draw(1265,center,bits(90.f),bits(130.f),bits(height),angle,bits(shade),v);
        BufferedDraw::Flush();
        assert(capture.calls==1 && capture.texture==1265);
        const auto& state=RenderState::Get();
        std::memcpy(capture.color,state.color,sizeof(capture.color));
        std::memcpy(capture.uv,state.uv,sizeof(capture.uv));
        if (draw==BeforeRing) old=capture;
        else assert(!std::memcmp(&old,&capture,sizeof(capture)));
    }
}

static void benchmark()
{
    record=false;
    float center[]{18700,5300,21};
    constexpr int calls=16384;
    std::array<double,11> a,b;
    for (int round=-1; round<11; ++round) {
        for (int i:{0,1}) {
            const bool old=(round+1+i)%2;
            const auto draw=old ? BeforeRing : Effect_DrawRing;
            const auto start=std::clock();
            for (int n=0;n<calls;++n)
                draw(1265,center,bits(90.f),bits(130.f),bits(180.f),n%3600*.1f,0,0);
            BufferedDraw::Flush();
            if (round>=0) (old?a:b)[round]=1.e9*(std::clock()-start)/(CLOCKS_PER_SEC*double(calls));
        }
    }
    std::sort(a.begin(),a.end());
    std::sort(b.begin(),b.end());
    std::printf("Median CPU ns/ring %.1f -> %.1f\n",a[5],b[5]);
}

int main(int argc,char**)
{
    std::mt19937 rng(471);
    for (int n=0;n<3600;++n) {
        float center[]{float(rng()%25000),float(rng()%15000),float(int(rng()%160)-80)};
        for (const float sign:{-1.f,1.f}) {
            compare(sign*(n*.1f),0,0,center,180);
            compare(sign*(n*.1f),float(n%13)*-.125f,0.625f,center,-18);
        }
    }
    std::puts("PASS 14400 rings, 691200 vertices, submission order, color and UV");
    if (argc>1) benchmark();
}
