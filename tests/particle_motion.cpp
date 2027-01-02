// Real impact and smoke creators and particle simulation on a synthetic
// height field. Compare every slot, drift and next RNG value on each tick.
#include "stdafx.h"
#include "game/frame/RenderFxSnapshots.h"
#include <algorithm>
#include "platform/ITimer.h"
#include <cfenv>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <random>
#include <chrono>
#ifdef MU_NODE_CLOCK
#include <emscripten.h>
EM_JS(double, NodeCpuMicros, (), {
    const cpu = process.cpuUsage();
    return cpu.user + cpu.system;
});
#else
#include <thread>
#endif

extern "C" { BYTE OffsetInventoryItems[64 * 0x44]{}; }
void ReferenceParticles();
void ControlParticles();
Platform::ITimer& Platform::GetTimer() { std::abort(); }
#ifdef MU_AUDIT_ROTATIONS
#include "particle_audit.h"
#else
void RenderFxSnapshots_New(const void*) {}
#endif
void ItemDrop_SetupRenderRef(BYTE*) { std::abort(); }
void AddTerrainLight(float,float,const float*,int) { std::abort(); }
HRESULT PlayBuffer(int,const OBJECT*,BOOL) { std::abort(); }
static int heights;
float RequestTerrainHeight(float x,float y) { ++heights; return (x-y)*.003f; }

static long long stamp()
{
#ifdef MU_NODE_CLOCK
    return static_cast<long long>(NodeCpuMicros())*1000;
#else
    timespec t{};
    if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&t)) std::abort();
    return t.tv_sec*1000000000LL+t.tv_nsec;
#endif
}

struct State {
    PARTICLE slots[kParticlePoolSize];
    float pos[3], vel[2];
    int hint;
    void read() {
        std::memcpy(slots,Particles,sizeof(slots));
        std::memcpy(pos,g_ParticleDriftPosition,sizeof(pos));
        std::memcpy(vel,g_ParticleDriftVelocity,sizeof(vel));
        hint = g_ParticleFreeHint;
    }
    void restore() const {
        std::memcpy(Particles,slots,sizeof(slots));
        std::memcpy(g_ParticleDriftPosition,pos,sizeof(pos));
        std::memcpy(g_ParticleDriftVelocity,vel,sizeof(vel));
        g_ParticleFreeHint = hint;
    }
};
static State before, after;
static void check(const State& expected)
{
    assert(!std::memcmp(expected.slots,Particles,sizeof(Particles)));
    assert(!std::memcmp(expected.pos,g_ParticleDriftPosition,sizeof(expected.pos)));
    assert(!std::memcmp(expected.vel,g_ParticleDriftVelocity,sizeof(expected.vel)));
    assert(expected.hint==g_ParticleFreeHint);
}

// 0 is empty. 1..4 emit 21 particles per impact, 5 uses randomized
// smoke, 6..9 exercise equal, changing, partly shared and signed-zero
// inputs. 10 keeps directions stable across changes of math context.
static int prepare(int mode, int tick, std::mt19937& random)
{
    float point[3]={20100.f,7500.f,117.f+float(tick%37)};
    float angle[3]={1.f,0,35.f}, light[3]={1.f,.5f,.25f};
#ifdef MU_AUDIT_ROTATIONS
    prepareCombat(mode,tick,random,point,angle,light);
#else
    if (mode>=32) {
        // Keep the chosen occupancy across natural expirations. Refill holes
        // in allocator order with different types at moving world positions.
        constexpr int counts[] = {32,256,1536,kParticlePoolSize,kParticlePoolSize};
        constexpr int types[] = {BITMAP_SPARK,BITMAP_SMOKE,BITMAP_FIRE,BITMAP_SHINY,
                                 BITMAP_BUBBLE,BITMAP_SPARK,BITMAP_SMOKE,BITMAP_SMOKE};
        constexpr int subtypes[] = {0,3,0,0,0,2,1,10};
        const int count=counts[mode-32];
        for (int i=0; i<count; ++i) {
            auto& p=Particles[i];
            if (!p.Live) {
                const int kind=random()%8;
                point[0]=20100.f+float((tick*3+i)%101);
                point[1]=7500.f-float((tick+i)%53);
                angle[2]=float(random()%360);
                assert(Particle_Spawn(types[kind],point,angle,light,subtypes[kind],1.f,0)==i);
            }
            // In the final case, turn one eighth of the live slots each tick.
            if (mode==36 && i%8==tick%8) p.Angle[2]=float(random()%360);
        }
    } else if (mode>=28) {
        // Refill the same slots with controlled inputs. Mode 29 switches
        // between two types while preserving the direction and velocity.
        std::memset(Particles,0,sizeof(Particles));
        for (int i=0; i<512; ++i) {
            const bool smoke=mode==29 && ((i+tick/2)&1);
            const int type=smoke ? BITMAP_SMOKE : BITMAP_SPARK;
            assert(Particle_Spawn(type,point,angle,light,smoke ? 10:i%4,1.f,0)==i);
            auto& particle=Particles[i];
            particle.Angle[0]=float(i%27);
            particle.Angle[1]=0.f;
            particle.Angle[2]=float(i%360);
            for (int axis=0;axis<3;++axis) {
                float speed=float(i%13-axis)/8.f;
                if (mode==28) speed=float(int(random()%513)-256)/8.f;
                if (mode==30) speed=(tick+axis)%2 ? -0.f:0.f;
                particle.Velocity[axis]=speed;
            }
            if (mode==30) {
                particle.Position[0]=particle.Position[1]=particle.Position[2]=-0.f;
                particle.Gravity=-0.f;
            }
        }
    } else if (mode>=11) {
        // Route births through the game allocator, including the final slot.
        // Cycle 12 leaves just that survivor above a run of expired slots.
        const auto clear=[] { std::memset(Particles,0,sizeof(Particles)); };
        const auto smoke=[&](int life) {
            int slot=Particle_Spawn(BITMAP_SMOKE,point,angle,light,10,1.f,0);
            assert(slot>=0 && slot<kParticlePoolSize && Particles[slot].Live);
            Particles[slot].LifeTime=life;
            return slot;
        };
        if (mode>=22) {
            // Reach the final slot through regular births, then let most
            // expire at once. Vary hole size without changing scan order.
            if (!(tick%53)) {
                clear();
                for (int i=0; i<kParticlePoolSize; ++i) {
                    bool keep=i==kParticlePoolSize-1;
                    switch (mode) {
                        case 22: keep |= i==0; break;
                        case 23: keep |= random()%100==0; break;
                        case 24: keep |= random()%8==0; break;
                        case 25: keep |= i%2==0; break;
                        case 26: keep |= i%96<48; break;
                        case 27: keep |= i>=kParticlePoolSize-128; break;
                    }
                    assert(smoke(keep ? 55:1)==i);
                }
            }
        } else if (mode==11) {
            if (!(tick%58)) Effect_SkillImpactBurst(0,0,point,angle);
        } else if (mode==12) {
            if (!(tick%37)) {
                clear();
                for (int i=0; i<kParticlePoolSize; ++i)
                    assert(smoke(i==kParticlePoolSize-1 ? 30:1)==i);
                assert(g_ParticleFreeHint==kParticlePoolSize);
                assert(Particle_Spawn(BITMAP_SMOKE,point,angle,light,10,1.f,0)==0);
            } else if (tick%37==7) {
                assert(smoke(3)==0);
            }
        } else if (mode==13) {
            if (!(tick%19)) clear();
            if (tick%19<6) for (int i=0; i<32; ++i) Effect_SkillImpactBurst(0,0,point,angle);
        } else if (mode==14) {
            // Long-lived scattered slots, then refill low holes each tick.
            int births=tick%47==0 ? 1400 : 27;
            for (int i=0; i<births; ++i) smoke(1+int(random()%23));
        } else if (mode==15) {
            if (tick%31==0) smoke(1);
        } else {
            // Reload between two allocations without resetting the hint.
            if (tick%11==0) {
                for (int i=0; i<32; ++i) smoke(2);
                clear();
                assert(smoke(5)==32);
            }
        }
    } else if (mode>=1 && mode<=4) {
        const int impacts[]={0,1,4,16,48};
        for (int i=0; i<impacts[mode]; ++i) {
            angle[2] = float(random()%360);
            Effect_SkillImpactBurst(0,0,point,angle);
        }
    } else if (mode>=5) {
        for (int i=0; i<kParticlePoolSize; ++i) {
            auto& p = Particles[i];
            if (!p.Live) {
                assert(Particle_Spawn(BITMAP_SMOKE,point,angle,light,mode==5 ? 3:10,1.f,0)==i);
                if (mode!=5) for (float& v:p.Velocity) v = (int(random()%601)-300)/16.f;
            }
            if (mode==7 || (mode==8 && i%8==tick%8)) {
                for (float& v:p.Angle) v = (int(random()%720000)-360000)/1000.f;
            } else if (mode==9) {
                p.Angle[0] = ((i+tick)&1) ? -0.f : 0.f;
                p.Angle[1] = (i%4) ? 0.f : -0.f;
                p.Angle[2] = float(i%360);
                p.Velocity[0] = p.Position[2] = -0.f;
                p.Velocity[1] = p.Velocity[2] = 0.f;
            }
        }
    }
#endif
    int live=0;
    for (const auto& p : Particles) live += bool(p.Live);
    return live;
}

int main(int argc, char** argv)
{
    assert(argc==4 || argc==5);
    const int seed=std::atoi(argv[1]), ticks=std::atoi(argv[2]), gap=std::atoi(argv[3]);
    assert(seed>0 && ticks>0 && gap>=0);
    std::mt19937 random(seed);
#ifdef MU_AUDIT_ROTATIONS
    const int count=5, first=17;
#else
    const bool lifecycle=argc==5 && !std::strcmp(argv[4],"lifecycle");
    const bool holes=argc==5 && !std::strcmp(argv[4],"holes");
    const bool reuse=argc==5 && !std::strcmp(argv[4],"reuse");
    const bool mixed=argc==5 && !std::strcmp(argv[4],"mixed");
    const int count=mixed ? 5 : reuse ? 4 : (holes || lifecycle) ? 6:11;
    const int first=mixed ? 32 : reuse ? 28 : holes ? 22 : lifecycle ? 11:0;
#endif
    const float radians=Math_DegreesToRadians;
#ifndef MU_NODE_CLOCK
    const int rounding=std::fegetround();
#endif
    for (int index=0; index<count; ++index) {
        const int mode=first+(index+seed)%count;
        Math_DegreesToRadians=radians;
#ifndef MU_NODE_CLOCK
        assert(!std::fesetround(rounding));
#endif
        before={};
        before.restore();
        std::memset(g_ParticleOwner,0,sizeof(g_ParticleOwner));
        for (int tick=0; tick<ticks; ++tick) {
            if (mode==10 || mode==31) {
                Math_DegreesToRadians = tick%4<2 ? radians : radians*1.5f;
#ifndef MU_NODE_CLOCK
                assert(!std::fesetround(tick%2 ? FE_DOWNWARD : FE_TONEAREST));
#endif
            }
            const auto rng = random();
            std::srand(rng);
            WorldTime = tick*40.f;
            const int live=prepare(mode,tick,random);
            before.read();
            // Repeat with identical simulation input. Alternate the first
            // implementation and rotate an independent reference control.
            int draws=0,next=0;
            long long times[3]{};
            int order[] = {0,1,2};
            std::shuffle(std::begin(order),std::end(order),random);
            for (int k=0; k<3; ++k) {
                const int which=order[k];
                before.restore();
                heights=0;
                std::srand(rng+1);
#ifndef MU_AUDIT_ROTATIONS
                const auto start=stamp();
#endif
                if (which==1) MoveParticles();
                else if (which==2) ControlParticles();
                else ReferenceParticles();
#ifndef MU_AUDIT_ROTATIONS
                times[which]=stamp()-start;
#endif
                if (!k) {
                    after.read();
                    draws=heights; next=std::rand();
                } else {
                    check(after);
                    assert(draws==heights && next==std::rand());
                }
            }
#ifdef MU_AUDIT_ROTATIONS
            reportCombat(seed,mode,tick,live,before.slots);
#else
            std::printf("%d,%d,%d,%d,%d,%d,%lld,%lld,%lld\n",seed,mode,tick,live,draws,
                        100*order[0]+10*order[1]+order[2],times[0],times[1],times[2]);
#endif
#ifndef MU_NODE_CLOCK
            if (gap) std::this_thread::sleep_for(std::chrono::milliseconds(gap));
#endif
        }
        std::fflush(stdout);
    }
    Math_DegreesToRadians=radians;
#ifndef MU_NODE_CLOCK
    assert(!std::fesetround(rounding));
#endif
}
