// Build three independent translation units so a reference run never
// warms the candidate's static weave. Keep all 208 nodes in game order.
#include "game/entity/PaladinDrape.h"
#include <array>
#include <cassert>
#include <cmath>
#include <cstring>

using Input = std::array<float,26>;
#ifdef CAPE_KERNEL
extern "C" bool CAPE_KERNEL(ClothNode* nodes, const Input& input, unsigned tick) {
    PaladinCape::Frame f;
    static_assert(sizeof(f)==sizeof(input) && std::is_trivially_copyable_v<decltype(f)>);
    std::memcpy(&f,input.data(),sizeof(f));
    return PaladinCape::step(nodes,f,tick);
}
#else
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <random>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
// Bypass terminal input conversion for the binary float stream.
EM_JS(int, readInput, (void* data, int bytes), {
    if (!Module.capeInput) {
        Module.capeInput=require('fs').readFileSync(0);
        Module.capeOffset=0;
    }
    const p=Module.capeOffset;
    if (bytes===0) return p===Module.capeInput.length;
    if (p+bytes>Module.capeInput.length) return 0;
    HEAPU8.set(Module.capeInput.subarray(p,p+bytes),data);
    Module.capeOffset+=bytes;
    return 1;
});
EM_JS(double, nodeCpuMicros, (), {
    const t=process.cpuUsage();
    return t.user+t.system;
});
#else
#include <thread>
#endif
static long long nowNs() {
#ifdef __EMSCRIPTEN__
    return static_cast<long long>(nodeCpuMicros())*1000;
#else
    timespec t{};
    if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&t)) std::abort();
    return t.tv_sec*1000000000LL+t.tv_nsec;
#endif
}
extern "C" {
bool baseline(ClothNode*,const Input&,unsigned);
bool candidate(ClothNode*,const Input&,unsigned);
bool control(ClothNode*,const Input&,unsigned);
}

int main(int argc,char** argv) {
    assert(argc==4);
    const int seed=std::atoi(argv[1]), ticks=std::atoi(argv[2]), gap=std::atoi(argv[3]);
    assert(seed>=0 && ticks>0 && gap>=0);
    std::mt19937 rng(4109+seed);
    const decltype(&baseline) kernels[]={&baseline,&candidate,&control};
    for (int scene=0;scene<5;++scene) {
        ClothNode nodes[3][PaladinCape::Count]{};
        for (int tick=0;tick<ticks;++tick) {
            Input input;
#ifdef __EMSCRIPTEN__
            assert(readInput(input.data(),sizeof(input)));
#else
            assert(std::fread(input.data(),sizeof(input),1,stdin)==1);
#endif
            for (float f:input) assert(std::isfinite(f));
            const unsigned index=seed*853+tick;
            int order[]={0,1,2};
            std::shuffle(order,order+3,rng);
            long long elapsed[3]{};
            bool continuous[3]{};
            for (int which:order) {
                const auto start=nowNs();
                continuous[which]=kernels[which](nodes[which],input,index);
                elapsed[which]=nowNs()-start;
            }
            for (int k=1;k<3;++k) {
                assert(continuous[0]==continuous[k]);
                assert(!std::memcmp(nodes[0],nodes[k],sizeof(nodes[0])));
            }
            if (!tick) assert(!continuous[0]);
            for (const auto& n:nodes[0]) {
                for (float x:n.Position) assert(std::isfinite(x));
                for (float x:n.Velocity) assert(std::isfinite(x));
            }
            std::printf("%d,%d,%d,%d,%d,%lld,%lld,%lld\n",seed,scene,tick,int(!continuous[0]),
                        100*order[0]+10*order[1]+order[2],elapsed[0],elapsed[1],elapsed[2]);
#ifndef __EMSCRIPTEN__
            if (gap) std::this_thread::sleep_for(std::chrono::milliseconds(gap));
#endif
        }
        std::fflush(stdout);
    }
#ifdef __EMSCRIPTEN__
    assert(readInput(nullptr,0));
#else
    assert(std::fgetc(stdin)==EOF && !std::ferror(stdin));
#endif
}
#endif
