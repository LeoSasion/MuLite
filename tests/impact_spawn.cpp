// Compare complete pools, allocation events and subsequent RNG state.
// 0/1 are single and repeated hits. 2 fills holes. 3 scans a full pool.
// 4/5 vary spark angles and rounding. 6 starts with an exhausted hint.
// 7/8 hit the last slots part way through a burst or on its primary.
#include "stdafx.h"
#include "game/frame/RenderFxSnapshots.h"
#include "platform/ITimer.h"
#include <algorithm>
#include <cassert>
#include <cfenv>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <random>
#include <chrono>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
EM_JS(double,cpuTime,(),{
    let c=process.cpuUsage();
    return c.user+c.system;
});
#else
#include <thread>
#endif
extern "C" { BYTE OffsetInventoryItems[64 * 0x44]{}; }
Platform::ITimer& Platform::GetTimer() { std::abort(); }
void ItemDrop_SetupRenderRef(BYTE*) { std::abort(); }
void AddTerrainLight(float,float,const float*,int) { std::abort(); }
HRESULT PlayBuffer(int,const OBJECT*,BOOL) { std::abort(); }
float RequestTerrainHeight(float,float) { std::abort(); }
static int touched[kParticlePoolSize],saved[kParticlePoolSize],writes;
void RenderFxSnapshots_New(const void* p) {
    assert(writes<kParticlePoolSize);
    touched[writes++]=static_cast<const PARTICLE*>(p)-Particles;
}
static long long now() {
#ifdef __EMSCRIPTEN__
    return static_cast<long long>(cpuTime())*1000;
#else
    timespec t{};
    if(clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&t))std::abort();
    return t.tv_sec*1000000000LL+t.tv_nsec;
#endif
}
extern decltype(Particle_Spawn) oldSpawn, currSpawn, copySpawn;
extern decltype(Effect_SkillImpactBurst) oldBurst, currBurst, copyBurst;
extern int oldHint, currHint, copyHint;
static struct State {
    PARTICLE slots[kParticlePoolSize];
    decltype(g_ParticleOwner) owners;
    void store() {
        std::memcpy(slots,Particles,sizeof(slots));
        std::memcpy(owners,g_ParticleOwner,sizeof(owners));
    }
    void restore() const {
        std::memcpy(Particles,slots,sizeof(slots));
        std::memcpy(g_ParticleOwner,owners,sizeof(owners));
    }
} before,after;
int main(int argc,char** argv) {
    assert(argc==4);
    const int seed=std::atoi(argv[1]), rounds=std::atoi(argv[2]), delay=std::atoi(argv[3]);
    std::mt19937 random(seed);
    int* const hints[]={&oldHint,&currHint,&copyHint};
    decltype(&Particle_Spawn) spawn[]={oldSpawn,currSpawn,copySpawn};
    decltype(&Effect_SkillImpactBurst) impact[]={oldBurst,currBurst,copyBurst};
    const float factor=Math_DegreesToRadians;
    for(int round=0;round<rounds;++round) {
        for (int run=0;run<9;++run) {
            const int mode=(seed+round+run)%9;
            Math_DegreesToRadians=mode==5 && round%2 ? 1.5f*factor:factor;
#ifndef __EMSCRIPTEN__
            assert(!std::fesetround(mode==5 && round%3 ? FE_DOWNWARD:FE_TONEAREST));
#endif
            const int size[]={1,32,64,64,128,128,128,4,1};
            for(int i=0;i<kParticlePoolSize;++i) {
                Particles[i].Live=mode==2 ? i%4!=0 : mode==3 || mode==6 ||
                    (mode==7 && i<kParticlePoolSize-11) || (mode==8 && i<kParticlePoolSize-1);
                g_ParticleOwner[i]=i+1;
            }
            float light[]={1.f,.5f,.25f};
            float angle[]={1.f,0.f,float(random()%360)};
            float point[]={20100.f,7500.f,128.f};
            before.store();
            int order[]={0,1,2};
            std::shuffle(order,order+3,random);
            auto ticket=random();
            long long elapsed[3]{};
            int next=0,count=0,end=0;
            for(int j=0;j<3;++j) {
                int which=order[j];
                before.restore();
                writes=0;
                int& hint=*hints[which];
                hint=mode==6 ? kParticlePoolSize:0;
                std::srand(ticket);
                auto start=now();
                for(int i=0;i<size[mode];++i) {
                    if (mode==4 || mode==5) {
                        float dir[]={mode==4 ? float(i%27):1.f,mode==4 && i%2 ? -0.f:0.f,angle[2]};
                        spawn[which](BITMAP_SPARK,point,dir,light,i%4,1.f,0);
                    } else impact[which](0,0,point,angle);
                }
                elapsed[which]=now()-start;
                if(!j) {
                    after.store();
                    count=writes;next=std::rand();end=hint;
                    std::memcpy(saved,touched,count*sizeof(int));
                } else {
                    assert(next==std::rand() && count==writes && end==hint);
                    assert(!std::memcmp(saved,touched,count*sizeof(int)));
                    assert(!std::memcmp(after.slots,Particles,sizeof(Particles)));
                    assert(!std::memcmp(after.owners,g_ParticleOwner,sizeof(g_ParticleOwner)));
                }
            }
            const int expected[]={21,672,1344,0,128,128,0,11,1};
            assert(writes==expected[mode]);
            std::printf("%d,%d,%d,%d,%d,%lld,%lld,%lld\n",seed,mode,round,count,
                100*order[0]+10*order[1]+order[2],elapsed[0],elapsed[1],elapsed[2]);
#ifndef __EMSCRIPTEN__
            std::this_thread::sleep_for(std::chrono::milliseconds(delay));
#endif
        }
    }
}
