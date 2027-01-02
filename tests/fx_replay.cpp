// Both revisions see the same real pool layout. No scene or GPU is required.
#include "stdafx.h"
#include "game/frame/RenderFxSnapshots.h"
#include "game/frame/RenderDerivedState.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <new>
#ifdef FX_SCATTER
#include <numeric>
#endif
#ifdef FX_MEDIAN
#include <time.h>
#endif
#include <random>
#include <thread>
#include <vector>
#ifdef FX_DIAGNOSTICS
#include <sys/resource.h>
#endif
#ifdef FX_SAMPLE_STEPS
#include <unistd.h>
#endif

int SceneFlag=5;
DWORD EnableMainRender=1, LoadingWorld=0;
std::uintptr_t Models=0;
OBJECT Effects[kEffectPoolSize]{}, Boids[TowerBatCount]{}, Butterfles[10]{}, Planes[100]{};
JOINT Joints[kJointPoolSize]{};
PARTICLE Particles[kParticlePoolSize]{};
char g_RenderPool_07c608a8[100 * 0x2f0]{};
void RenderDerivedState_Cancel() {}
void RenderDerivedState_Forget(const void*) {}
void RenderDerivedState_SaveFx(void*,std::size_t,bool) {}

#ifdef FX_COMPARE_PAIRS
const std::vector<std::uint16_t>& OldPaired(RenderFxPool);
#endif
void OldBeginStep();
void OldEndStep();
void OldReset();
void OldNew(const void*);
bool OldRead(RenderFxPool,int,RenderFxView&);
void OldDrawFx(float);
void DrawFx(float);

// Phase profiling is opt-in. Keep the original sample format and timing
// loop for regression, benchmark and sanitizer builds.
enum Phase { OldBegin, Begin, OldFinish, Finish, OldClear, Clear, OldApply, Apply,
             CheckInput, CopyDraw, CheckOutput, AllPhases };
#ifdef FX_DIAGNOSTICS
static constexpr auto PhaseCount=AllPhases;
static rusage Usage()
{
    rusage value{};
    if (getrusage(RUSAGE_SELF,&value)) std::abort();
    return value;
}
static rusage stepStart{},stepEnd{};
#else
static constexpr auto PhaseCount=CheckInput;
#endif
#ifdef FX_PROFILE_PHASES
struct Cost {
    std::clock_t ticks;
    size_t calls, bytes;
#ifdef FX_DIAGNOSTICS
    long switches;
    double elapsed;
#endif
};
static Cost costs[PhaseCount];
static size_t allocations, requested, occupied;
static const char* const labels[]={"old_begin","begin","old_end","end","old_reset","reset","old_apply","apply"
#ifdef FX_DIAGNOSTICS
                                  ,"check_input","copy_draw","check_output"
#endif
};
static_assert(std::size(labels)==PhaseCount);

void* operator new(size_t size) {
    ++allocations;
    requested+=size;
    if (void* p=std::malloc(size ? size : 1)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p,size_t) noexcept { std::free(p); }
#endif
template<class F> static void Measure(Phase phase,F run) {
#ifdef FX_PROFILE_PHASES
    if (phase>=PhaseCount) { run(); return; }
#ifdef FX_DIAGNOSTICS
    const auto usage=Usage();
    const auto wall=std::chrono::steady_clock::now();
#endif
    auto& c=costs[phase];
    const auto before=allocations, bytes=requested;
    const auto start=std::clock();
    run();
    c.ticks+=std::clock()-start;
    c.calls+=allocations-before;
    c.bytes+=requested-bytes;
#ifdef FX_DIAGNOSTICS
    c.elapsed+=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-wall).count();
    c.switches+=Usage().ru_nivcsw-usage.ru_nivcsw;
#endif
#else
    run();
#endif
}

struct Domain {
    unsigned char* base;
    std::size_t bytes;
    int count;
    std::vector<unsigned char> input, result;
    Domain(void* pool, std::size_t stride, int size):
        base(static_cast<unsigned char*>(pool)), bytes(stride), count(size),
        input(bytes*count), result(bytes*count) {}
    unsigned char* slot(int i) { return base+bytes*i; }
};
static Domain domains[]{
    {Effects,sizeof(OBJECT),kEffectPoolSize}, {Joints,sizeof(JOINT),kJointPoolSize},
    {Particles,sizeof(PARTICLE),kParticlePoolSize}, {Boids,sizeof(OBJECT),TowerBatCount},
    {Butterfles,sizeof(OBJECT),10}, {g_RenderPool_07c608a8,0x2f0,100}, {Planes,sizeof(OBJECT),100}
};
static_assert(std::size(domains)==int(RenderFxPool::Count));

// Verify the first, possibly scattered publication before another capture
// can overwrite its dense sample indices. Neither layer may alias live data.
static void CheckFirstPublication()
{
    for (int pool=0;pool<int(std::size(domains));++pool) {
        auto& d=domains[pool];
        for (int i=0;i<d.count;++i) {
            const auto* slot=d.slot(i);
            RenderFxView view;
            const bool live=RenderFxSnapshots_Read(RenderFxPool(pool),i,view);
            assert(live==(slot[0]!=0));
            if (!live) continue;
            assert(!view.continuous && view.slot==slot && view.current!=slot);
            assert(view.previous==view.current && view.bytes==d.bytes);
            assert(!std::memcmp(view.current,slot,d.bytes));
        }
    }
}

static void CompareInputs()
{
    int domain=0;
    for (auto& d: domains) {
        const auto id=RenderFxPool(domain++);
        assert(RenderFxSnapshots_Count(id)==d.count);
#ifdef FX_COMPARE_PAIRS
        assert(OldPaired(id)==RenderFxSnapshots_Paired(id));
#endif
        for (int i=0;i<d.count;++i) {
#ifdef FX_PROFILE_PHASES
            occupied+=d.slot(i)[0]!=0;
#endif
            RenderFxView a,b;
            const bool live=OldRead(id,i,a);
            assert(live==RenderFxSnapshots_Read(id,i,b));
            if (!live) continue;
            assert(a.slot==b.slot && a.slot==d.slot(i) && a.bytes==d.bytes && b.bytes==d.bytes);
            assert(a.continuous==b.continuous && (a.current==a.slot)==(b.current==b.slot));
            assert(!std::memcmp(a.previous,b.previous,d.bytes));
            assert(!std::memcmp(a.current,b.current,d.bytes));
        }
        std::memcpy(d.input.data(),d.base,d.input.size());
    }
}

// Attribute reference copies and byte checks separately from the game code.
// Measure passes these calls straight through unless diagnostics are enabled.
static void Compare(int step)
{
    Measure(CheckInput,CompareInputs);
    const float fraction=(step%41)/40.f;
    Measure(OldApply,[&]{ OldDrawFx(fraction); });
    Measure(CopyDraw,[]{
        for (auto& d:domains) {
            std::memcpy(d.result.data(),d.base,d.result.size());
            std::memcpy(d.base,d.input.data(),d.input.size());
        }
    });
    Measure(Apply,[&]{ DrawFx(fraction); });
    Measure(CheckOutput,[]{
        for (auto& d:domains) {
            assert(!std::memcmp(d.result.data(),d.base,d.result.size()));
            std::memcpy(d.base,d.input.data(),d.input.size());
        }
    });
}

// Exercise every linear and angular channel used by ApplyFx, including
// signed zero, action changes, wrap, teleport and the distance boundary.
static void CheckPresentationFields()
{
    Tower::ready=true;
    LoadingWorld=0;
    EnableMainRender=1;
    OldReset(); RenderFxSnapshots_Reset();
    auto missing=[](RenderFxPool pool,int slot) {
        auto* sentinel=domains[0].base;
        RenderFxView view{sentinel,sentinel,sentinel,1,true};
        assert(!RenderFxSnapshots_Read(pool,slot,view));
        assert(!view.slot && !view.previous && !view.current && !view.bytes && !view.continuous);
    };
    missing(RenderFxPool(-1),0);
    missing(RenderFxPool::Count,0);
    missing(RenderFxPool::Particles,-1);
    missing(RenderFxPool::Particles,kParticlePoolSize);
    for (auto& d:domains) std::memset(d.base,0,d.input.size());
    missing(RenderFxPool::Effects,0);
    auto scene=[](bool end) {
        for (auto* o:{Effects,Boids,Butterfles,Planes}) {
            o->Live=1;
            o->CurrentAction=3;
            o->PriorAction=2;
            o->AnimationFrame=end ? 1.5f : .75f;
            o->PriorAnimationFrame=end ? 1.f : .25f;
            o->Scale=end ? 1.25f : .875f;
            o->Alpha=end ? -0.f : .875f;
            for (int axis=0;axis<3;++axis) {
                o->Position[axis]=end ? 54.75f-axis : 3.5f+axis;
                o->Angle[axis]=end ? 1.f-axis : 359.f+axis;
                o->HeadAngle[axis]=end ? 360.f-axis : -1.f-axis;
            }
        }
        for (int i=1;i<9;++i) {
            auto& o=Effects[i];
            o=Effects[0];
            if (i<4) o.Teleport=i;
            if (end && i==4) ++o.CurrentAction;
            if (end && i==5) ++o.PriorAction;
            if (end && i==6) o.AnimationFrame=.5f;
            if (i>=7) o.Position[0]=end ? float(400+i-7) : 0.f;
            if (i>=7) o.Position[1]=o.Position[2]=0;
        }
        auto& joint=Joints[0];
        auto& particle=Particles[0];
        joint.Live=particle.Live=g_RenderPool_07c608a8[0]=1;
        joint.Scale=particle.Scale=end ? -0.f : .5f;
        particle.Gravity=end ? -.25f : .75f;
        particle.Rotation=end ? 359.f : 1.f;
        const int count=1;
        std::memcpy(g_RenderPool_07c608a8+16,&count,4);
        for (int axis=0;axis<3;++axis) {
            joint.Position[axis]=particle.Position[axis]=end ? 4.f-axis : -9.f+axis;
            joint.Light[axis]=particle.Light[axis]=end ? .25f*axis : 1.25f-axis;
            joint.Angle[axis]=particle.Angle[axis]=end ? 358.f+axis : 2.f-axis;
            joint.TargetPosition[axis]=end ? 18.f-axis : -7.f+axis;
            std::memcpy(g_RenderPool_07c608a8+20+axis*4,&particle.Light[axis],4);
        }
    };
    scene(false);
    LoadingWorld=31;
    missing(RenderFxPool::Particles,0);
    LoadingWorld=0;
    OldBeginStep(); RenderFxSnapshots_BeginStep();
    OldEndStep(); RenderFxSnapshots_EndStep();
    OldBeginStep(); RenderFxSnapshots_BeginStep();
    scene(true);
    OldEndStep(); RenderFxSnapshots_EndStep();
    for (int tick:{0,1,20,39,40}) Compare(tick);
    for (auto& d:domains) std::memset(d.base,0,d.input.size());
    OldReset(); RenderFxSnapshots_Reset();
}

// Reuse an unchanged payload immediately before, during and after a
// step. A new allocation at a paired address must never inherit the old
// interpolation, including a second replacement within the same tick.
static void CheckSameIdentityReuse()
{
    Tower::ready=true;
    LoadingWorld=0;
    EnableMainRender=1;
    auto step=[] {
        OldBeginStep(); RenderFxSnapshots_BeginStep();
        OldEndStep(); RenderFxSnapshots_EndStep();
    };
    auto replace=[] {
        for (auto& d:domains) for (int i:{0,d.count-1}) {
            OldNew(d.slot(i));
            RenderFxSnapshots_New(d.slot(i));
        }
    };
    auto check=[](bool continuous) {
        for (int n=0;n<int(RenderFxPool::Count);++n) {
            auto& d=domains[n];
            for (int i:{0,d.count-1}) {
                RenderFxView v;
                assert(RenderFxSnapshots_Read(RenderFxPool(n),i,v));
                assert(v.continuous==continuous);
            }
        }
        Compare(17);
    };
    for (auto& d:domains) d.slot(0)[0]=d.slot(d.count-1)[0]=1;
    OldReset(); RenderFxSnapshots_Reset();
    step(); step(); check(true);
    // A change confined to the top byte of either type layout must
    // sever continuity, even when both lower bytes of a 32-bit type match.
    for (int n=0;n<int(RenderFxPool::Count);++n) {
        const auto pool=RenderFxPool(n);
        const bool wide=pool==RenderFxPool::Joints || pool==RenderFxPool::Particles ||
                        pool==RenderFxPool::Trails;
        auto* slot=domains[n].slot(0);
        const int byte=wide?7:3;
        slot[byte]^=0x80;
        RenderFxView a,b;
        assert(OldRead(pool,0,a) && RenderFxSnapshots_Read(pool,0,b));
        assert(!a.continuous && !b.continuous && a.current==slot && b.current==slot);
        slot[byte]^=0x80;
    }
    check(true);
    // Introduce an unpaired middle slot while the endpoints stay live.
    // A sparse list from the last publication cannot account for the new
    // slot yet. On the following step all three must be paired in order.
    for (auto& d:domains) d.slot(d.count/2)[0]=1;
    step(); check(true);
    auto pairs=[](bool middle) {
        for (int n=0;n<int(RenderFxPool::Count);++n) {
            const auto& d=domains[n];
            const auto& list=RenderFxSnapshots_Paired(RenderFxPool(n));
            assert(list.size()==(middle ? 3u:2u));
            assert(list.front()==0 && list.back()==d.count-1);
            if (middle) assert(list[1]==d.count/2);
        }
    };
    pairs(false);
    step(); check(true); pairs(true);
    for (auto& d:domains) d.slot(d.count/2)[0]=0;
    step(); check(true); pairs(false);
    replace(); check(false); // published pair is still a draw candidate
    step(); check(false);    // replacement before BeginStep
    step(); check(true);
    OldBeginStep(); RenderFxSnapshots_BeginStep();
    replace(); replace();    // replacement between captures
    OldEndStep(); RenderFxSnapshots_EndStep();
    check(false);
    step(); check(true);
    for (auto& d:domains) d.slot(0)[0]=d.slot(d.count-1)[0]=0;
    OldReset(); RenderFxSnapshots_Reset();
}

// A context can disappear after BeginStep and match again before Draw.
// Never publish an interrupted step, including effects born inside it.
static void CheckInterruptedSteps()
{
    auto begin=[] { OldBeginStep(); RenderFxSnapshots_BeginStep(); };
    auto end=[] { OldEndStep(); RenderFxSnapshots_EndStep(); };
    auto valid=[](bool paired,bool published) {
        for (int k=0;k<int(std::size(domains));++k) {
            const auto pool=RenderFxPool(k);
            auto& d=domains[k];
            assert(RenderFxSnapshots_Paired(pool).size()==(paired ? 2u : 0u));
            for (int index:{0,d.count-1}) {
                RenderFxView v;
                assert(RenderFxSnapshots_Read(pool,index,v));
                assert(v.continuous==paired && (v.current!=v.slot)==published);
            }
        }
        Compare(19);
    };
    for (int mode=0;mode<5;++mode) {
        Tower::ready=true; LoadingWorld=30; EnableMainRender=1; SceneFlag=5;
        const auto models=Models;
        OldReset(); RenderFxSnapshots_Reset();
        for (auto& d:domains) d.slot(0)[0]=1;
        begin(); end(); begin(); end();
        begin();
        for (auto& d:domains) {
            auto* born=d.slot(d.count-1);
            OldNew(born); RenderFxSnapshots_New(born);
            born[0]=1;
        }
        switch (mode) {
            case 0: LoadingWorld=31; break;
            case 1: EnableMainRender=0; break;
            case 2: SceneFlag=4; break;
            case 3: Models^=1; break;
            case 4: Tower::ready=false; break;
        }
        end();
        Tower::ready=true; LoadingWorld=30; EnableMainRender=1; SceneFlag=5; Models=models;
        valid(false,false);
        begin(); end(); valid(false,true);
        begin(); end(); valid(true,true);
        for (auto& d:domains) d.slot(0)[0]=d.slot(d.count-1)[0]=0;
    }
    LoadingWorld=0;
    OldReset(); RenderFxSnapshots_Reset();
    std::puts("PASS 5 interrupted steps and two-step recovery across all pools");
}

#ifdef FX_PROFILE_PHASES
static constexpr int coldLive[][7]={
    {0,0,0,0,0,0,0}, {10,20,60,1,1,1,1}, {61,108,547,5,0,2,0},
    {200,712,2650,5,10,8,0}, {1000,2000,6000,5,10,100,100}
};
static_assert(std::size(coldLive[0])==std::size(domains));

static bool Selected(int i,int offset,int size,int live)
{
#ifdef FX_SCATTER
    // A permutation preserves each population, including the small pools.
    constexpr int stride=73;
    assert(std::gcd(stride,size)==1);
    return (i*stride+offset)%size<live;
#else
    return (i+offset)%size<live;
#endif
}

static bool CaptureHeader(std::FILE* file,const char* columns)
{
    if (std::fputs(columns,file)<0) return false;
    for (auto phase:{OldFinish,Finish,OldBegin,Begin})
        if (std::fprintf(file,",%s_us,%s_calls,%s_bytes",labels[phase],labels[phase],labels[phase])<0)
            return false;
    return std::fputc('\n',file)!=EOF;
}

static bool CaptureRow(std::FILE* file,int intervalMs)
{
    for (auto phase:{OldFinish,Finish,OldBegin,Begin}) {
        const auto& c=costs[phase];
        if (std::fprintf(file,",%.1f,%zu,%zu",1e6*c.ticks/CLOCKS_PER_SEC,c.calls,c.bytes)<0)
            return false;
    }
    if (std::fputc('\n',file)==EOF || std::fflush(file)) return false;
    if (intervalMs) std::this_thread::sleep_for(std::chrono::milliseconds(intervalMs));
    return true;
}

// Reset both implementations between profiles. Time only the first capture
// of each layer, keeping slot setup, retirements and verification outside.
static int ColdSamples(std::FILE* file,unsigned seed,int pairs,int intervalMs)
{
    if (!CaptureHeader(file,"pair,profile,flipped")) return 2;
    std::array<int,7> profiles{{0,1,2,3,4,5,6}};
    Tower::ready=true; LoadingWorld=0; EnableMainRender=1;
    for (int pair=0;pair<pairs;++pair) {
        std::mt19937 rng(seed+pair);
        std::shuffle(profiles.begin(),profiles.end(),rng);
        const bool flipped=pair%2;
        for (int id:profiles) {
            OldReset(); RenderFxSnapshots_Reset();
            OldBeginStep(); RenderFxSnapshots_BeginStep();
            int k=0;
            for (auto& d:domains) {
                const int count=coldLive[std::min(id,4)][k++];
                assert(count<=d.count);
                const int offset=rng()%d.count;
                for (int i=0;i<d.count;++i) {
                    auto* slot=d.slot(i);
                    slot[0]=Selected(i,offset,d.count,count);
                    // Keep the identity fields unchanged. Distinguish slots
                    // even when many share the same type, subtype and owner.
                    const std::uint32_t marker=0x3f000000u | (unsigned(k)<<16) | unsigned(i);
                    std::memcpy(slot+d.bytes-sizeof(marker),&marker,sizeof(marker));
                }
            }
            std::fill_n(costs,PhaseCount,Cost{});
            for (int j=0;j<2;++j) {
                if (flipped==j) Measure(OldFinish,OldEndStep);
                else Measure(Finish,RenderFxSnapshots_EndStep);
            }
            CheckFirstPublication();
            // From a full publication, retain only the first slot per
            // pool or replace every slot under the very same identity.
            if (id==5) for (auto& d:domains)
                for (int i=1;i<d.count;++i) d.slot(i)[0]=0;
            if (id==6) for (auto& d:domains) for (int i=0;i<d.count;++i) {
                OldNew(d.slot(i)); RenderFxSnapshots_New(d.slot(i));
            }
            for (int j=0;j<2;++j) {
                if (flipped==j) Measure(OldBegin,OldBeginStep);
                else Measure(Begin,RenderFxSnapshots_BeginStep);
            }
            OldEndStep(); RenderFxSnapshots_EndStep();
            Compare(pair%41);
            if (std::fprintf(file,"%d,%d,%d",pair,id,int(flipped))<0) return 2;
            if (!CaptureRow(file,intervalMs)) return 2;
        }
    }
    return 0;
}

// OpenWorld resets the histories and clears four pools, not all seven.
// Exercise delayed first use, ordinary growth, a hot burst after an
// interrupted step and a reload with surviving auxiliary slots.
// Only the two capture phases are timed, in alternating execution order.
static int RampSamples(std::FILE* file,unsigned seed,int rounds,int intervalMs)
{
    if (!CaptureHeader(file,"round,stage,flipped,occupied")) return 2;
    constexpr int stages[]={0,1,2,3,4,4,1,1,4,4,1};
    Tower::ready=true; EnableMainRender=1; LoadingWorld=0;
    for (int round=0;round<rounds;++round) {
        OldReset(); RenderFxSnapshots_Reset();
        for (auto* p:{&domains[0],&domains[1],&domains[2],&domains[6]})
            std::memset(p->base,0,p->input.size());
        std::mt19937 rng(seed+round/2);
        const bool flipped=round%2;
        for (int stage=0;stage<int(std::size(stages));++stage) {
            std::fill_n(costs,PhaseCount,Cost{});
            for (int j=0;j<2;++j) {
                if (flipped==j) Measure(OldBegin,OldBeginStep);
                else Measure(Begin,RenderFxSnapshots_BeginStep);
            }
            int active=0;
            for (int k=0;k<int(std::size(domains));++k) {
                auto& d=domains[k];
                const int offset=rng()%d.count;
                for (int i=0;i<d.count;++i) {
                    auto* slot=d.slot(i);
                    if (stage!=0) {
                        const bool live=Selected(i,offset,d.count,coldLive[stages[stage]][k]);
                        if (live && !slot[0]) { OldNew(slot); RenderFxSnapshots_New(slot); }
                        slot[0]=live;
                    }
                    if (!slot[0]) continue;
                    ++active;
                    const std::uint32_t marker=(unsigned(stage+1)<<20) | (unsigned(k)<<16) | unsigned(i);
                    std::memcpy(slot+d.bytes-sizeof(marker),&marker,sizeof(marker));
                }
            }
            if (stage==7) LoadingWorld=31;
            for (int j=0;j<2;++j) {
                if (flipped==j) Measure(OldFinish,OldEndStep);
                else Measure(Finish,RenderFxSnapshots_EndStep);
            }
            LoadingWorld=0;
            if (stage==0) CheckFirstPublication();
            Compare(stage+round%30);
            if (std::fprintf(file,"%d,%d,%d,%d",round,stage,int(flipped),active)<0) return 2;
            if (!CaptureRow(file,intervalMs)) return 2;
        }
    }
    return 0;
}

#endif

#ifdef FX_SAMPLE_STEPS
static void WriteSample(std::FILE* file,int step,double seconds,double process,double used,double elapsed)
{
    static const long page=sysconf(_SC_PAGESIZE);
    long total=0,rss=0;
    auto* stat=std::fopen("/proc/self/statm","r");
    if (!stat || page<=0) std::exit(2);
    const int fields=std::fscanf(stat,"%ld %ld",&total,&rss);
    if (std::fclose(stat) || fields!=2) std::exit(2);
    if (std::fprintf(file,"%d,%.6f,%.6f,%.1f,%.1f,%ld",step,seconds,process,
                     used,elapsed,rss*page/1024)<0) std::exit(2);
#ifdef FX_PROFILE_PHASES
    if (std::fprintf(file,",%zu",occupied)<0) std::exit(2);
    for (const auto& c:costs)
        if (std::fprintf(file,",%.1f,%zu,%zu",1e6*c.ticks/CLOCKS_PER_SEC,c.calls,c.bytes)<0) std::exit(2);
#endif
#ifdef FX_DIAGNOSTICS
    if (std::fprintf(file,",%ld,%ld,%ld,%ld",stepEnd.ru_minflt-stepStart.ru_minflt,
                     stepEnd.ru_majflt-stepStart.ru_majflt,stepEnd.ru_nvcsw-stepStart.ru_nvcsw,
                     stepEnd.ru_nivcsw-stepStart.ru_nivcsw)<0) std::exit(2);
    for (const auto& c:costs)
        if (std::fprintf(file,",%.1f,%ld",c.elapsed,c.switches)<0) std::exit(2);
#endif
    if (std::fputc('\n',file)==EOF || std::fflush(file)) std::exit(2);
}
#endif

static void Replay(int steps,unsigned seed,int hz,bool saturated,int intervalMs,std::FILE* samples)
{
    std::mt19937 random(seed);
    using Clock=std::chrono::steady_clock;
    std::vector<double> wall, cpu;
    if (saturated) {
        wall.reserve(1500); cpu.reserve(1500);
        for (auto& joint:Joints) joint.NumTails=25;
    }
    const auto start=Clock::now();
    for (int n=0;n<steps;++n) {
#ifdef FX_PROFILE_PHASES
        std::fill_n(costs,PhaseCount,Cost{});
        occupied=0;
#endif
#ifdef FX_DIAGNOSTICS
        stepStart=Usage();
#endif
        const auto tick=(saturated || samples) ? Clock::now() : start;
        const auto clocks=(saturated || samples) ? std::clock() : 0;
        // Alternate empty, busy and saturated pools. Include holes and the last slot.
        if (n%100==0) for (auto& d:domains)
            for (int i=0;i<d.count;++i)
                d.slot(i)[0]=(saturated || n%500==400 || (n%500 && (i%37==0 || i==d.count-1)));
        LoadingWorld=!saturated && n%59==27 ? 31 : 0;
        EnableMainRender=saturated || n%67!=45;
        Tower::ready=saturated || n%71!=24;
        Measure(OldBegin,OldBeginStep);
        Measure(Begin,RenderFxSnapshots_BeginStep);
        if (!saturated && n%53==29) {
            Measure(OldClear,OldReset);
            Measure(Clear,RenderFxSnapshots_Reset);
        }
        if (!saturated && n%47==22) Models^=1;
        for (auto& d:domains) {
            for (int j=0;j<10;++j) {
                const int i=random()%d.count;
                auto* p=d.slot(i);
                switch (random()%6) {
                case 0: if (!saturated) p[0]^=1; break;
                case 1: OldNew(p); RenderFxSnapshots_New(p); p[0]=1; break;
                case 2: p[4]^=1; break;
                default: break;
                }
            }
        }
        const int i=n%kJointPoolSize;
        Joints[i].Live=1;
        Joints[i].NumTails=n%MAX_JOINT_TAILS;
        Joints[i].Tails[0][0][0]=float(n%23);
        // Exercise every component, including newly extended and shrinking
        // tails. The old and new draws must still agree at both endpoints.
        auto& joint=Joints[0];
        joint.Live=1;
        joint.NumTails=(n*7LL)%MAX_JOINT_TAILS;
        for (int row=0;row<=joint.NumTails;++row)
            for (int corner=0;corner<4;++corner)
                for (int axis=0;axis<3;++axis)
                    joint.Tails[row][corner][axis]=((n%61)-30)*.125f+row+corner*3-axis;
        Effects[0].Live=Particles[0].Live=1;
        Effects[0].Position[0]=Particles[0].Position[0]=float(n%83);
        Effects[0].Angle[1]=n%2 ? 359.f : 1.f;
        const int length=1+n%30;
        g_RenderPool_07c608a8[0]=1;
        std::memcpy(g_RenderPool_07c608a8+16,&length,4);
        for (int side:{32,392}) for (int j=0;j<length*3;++j) {
            const float value=(n%23)*.5f+(side==32 ? j : -j);
            std::memcpy(g_RenderPool_07c608a8+side+j*4,&value,4);
        }
        Measure(OldFinish,OldEndStep);
        Measure(Finish,RenderFxSnapshots_EndStep);
        if (n%17==7) { OldNew(Effects); RenderFxSnapshots_New(Effects); }
        if (!saturated && n%97==63) {
            Measure(OldClear,OldReset);
            Measure(Clear,RenderFxSnapshots_Reset);
        }
        Compare(n);
        if (saturated || samples) {
            // Includes the reference, both draws, byte checks and restores.
            // Keep pacing sleeps, reporting and window sorting outside the sample.
            const auto endCpu=std::clock();
            const auto end=Clock::now();
#ifdef FX_DIAGNOSTICS
            stepEnd=Usage();
#endif
            const double used=1e6*(endCpu-clocks)/CLOCKS_PER_SEC;
            const double elapsed=std::chrono::duration<double,std::micro>(end-tick).count();
#ifdef FX_SAMPLE_STEPS
            WriteSample(samples,n+1,std::chrono::duration<double>(end-start).count(),
                        double(endCpu)/CLOCKS_PER_SEC,used,elapsed);
#endif
            if (saturated) {
                cpu.push_back(used);
                wall.push_back(elapsed);
            }
        }
        if (saturated && (wall.size()==1500 || n+1==steps)) {
            auto report=[n](const char* label,std::vector<double>& data) {
                std::sort(data.begin(),data.end());
                auto percentile=[&](int p) { return data[(data.size()*p+99)/100-1]; };
                auto slow=std::count_if(data.begin(),data.end(),[](double us) { return us>50000; });
                std::printf("SATURATED,%d,%s,%zu,%.1f,%.1f,%.1f,%.1f,%zu\n",
                            n+1,label,data.size(),percentile(50),percentile(95),percentile(99),
                            data.back(),std::size_t(slow));
                data.clear();
            };
            report("cpu_us",cpu); report("wall_us",wall);
        }
        if (hz) std::this_thread::sleep_until(start+std::chrono::microseconds(1000000LL*(n+1)/hz));
        // Shared machines can opt into a full rest after each completed step.
        // Never accumulate overdue ticks, even if the process was suspended.
        if (intervalMs && n+1<steps) std::this_thread::sleep_for(std::chrono::milliseconds(intervalMs));
        if ((n+1)%1500==0 || n+1==steps) {
            std::printf("PASS %d steps, 7 pools, snapshots and interpolated bytes, seed=%u, %.2fs\n",
                        n+1,seed,std::chrono::duration<double>(Clock::now()-start).count());
            std::fflush(stdout);
        }
    }
}

// Exercise transitions at five positions (including the first and last)
// before capture, mid-step and after publication. Also invalidate context.
static void CheckDenseTransitions()
{
    Tower::ready=true; LoadingWorld=0; EnableMainRender=1;
    auto change=[](int pos,int mode) {
        for (auto& d:domains) {
            const int ids[]={0,1,2,d.count/2,d.count-1};
            auto* p=d.slot(ids[pos]);
            if (mode==0) p[0]=0;
            else if (mode==1) p[4]^=1;
            else {
                if (mode==3) p[0]=0;
                OldNew(p); RenderFxSnapshots_New(p);
                p[0]=1;
            }
        }
    };
    OldReset(); RenderFxSnapshots_Reset();
    for (int n=0;n<100;++n) {
        for (auto& d:domains) for (int i=0;i<d.count;++i) {
            auto* p=d.slot(i);
            p[0]=1;
            p[4]=static_cast<unsigned char>(i+1);
            p[d.bytes-1]=static_cast<unsigned char>(i*17);
        }
        if (n%5==1) change((n/5)%5,n/25);
        OldBeginStep(); RenderFxSnapshots_BeginStep();
        if (n%5==2) change((n/5)%5,n/25);
        if (n==13 || n==81) { OldReset(); RenderFxSnapshots_Reset(); }
        if (n==38 || n==55) Models^=1;
        for (auto& d:domains) d.slot(d.count/2)[d.bytes-1]^=0x42;
        OldEndStep(); RenderFxSnapshots_EndStep();
        if (n%5==3) change((n/5)%5,n/25);
        Compare(n);
    }
    for (auto& d:domains) std::memset(d.base,0,d.input.size());
    OldReset(); RenderFxSnapshots_Reset();
    std::puts("PASS 100 saturated transitions and restored draw bytes");
}

// Start each history layer empty. Test both sides of a growth boundary,
// including a replacement exactly where the next allocation would begin.
static void CheckHistoryBoundaries()
{
    int cases=0;
    for (int k=0;k<int(std::size(domains));++k) {
        auto& d=domains[k];
        const int threshold=int((64*1024+d.bytes-1)/d.bytes);
        if (threshold>d.count) continue;
        auto trial=[&](int slots,int keep,int change) {
            assert(1<slots && slots<=d.count && keep<=slots);
            auto slot=[&](int n) { return d.slot(n*(d.count-1)/(slots-1)); };
            OldReset(); RenderFxSnapshots_Reset();
            OldBeginStep(); RenderFxSnapshots_BeginStep();
            for (int n=0;n<slots;++n) {
                auto* p=slot(n);
                p[0]=1;
                const auto marker=std::uint32_t(n+1);
                std::memcpy(p+d.bytes-sizeof(marker),&marker,sizeof(marker));
            }
            OldEndStep(); RenderFxSnapshots_EndStep();
            CheckFirstPublication();
            for (int n=keep;n<slots;++n) slot(n)[0]=0;
            if (change) {
                auto* p=slot(keep-1);
                if (change==1) p[4]^=1;
                else { OldNew(p); RenderFxSnapshots_New(p); }
            }
            OldBeginStep(); RenderFxSnapshots_BeginStep();
            for (int n=0;n<keep;++n) slot(n)[d.bytes-1]^=0x02;
            OldEndStep(); RenderFxSnapshots_EndStep();
            const auto& pairs=RenderFxSnapshots_Paired(RenderFxPool(k));
            assert(pairs.size()==std::size_t(keep-(change!=0)));
            Compare(++cases);
            std::memset(d.base,0,d.input.size());
        };
        for (int n:{threshold-1,threshold,threshold+1}) if (n<=d.count) trial(n,n,0);
        int power=1;
        while (power<threshold) power*=2;
        for (int n:{power-1,power,power+1,power+2}) if (n<=d.count) trial(n,n,0);
        for (int slots:{power+2,d.count}) {
            if (slots>d.count) continue;
            int half=1;
            while (half*2<slots) half*=2;
            trial(slots,half,0);
            trial(slots,half+1,0);
            trial(slots,half+1,1);
            trial(slots,half+1,2);
        }
    }
    OldReset(); RenderFxSnapshots_Reset();
    std::printf("PASS %d cold history transitions across pool and growth limits\n",cases);
}

enum class Pattern {
    Empty, Few, Sparse, Third, Stride3, Half, Stride2, Busy, Full, TinyPrefix,
    Hole, Random, Churn, NewSparse, NewDense, HotSingle, Count
};

static bool Active(Pattern pattern,Domain& d,int i,std::mt19937& random)
{
    switch (pattern) {
    case Pattern::Few: case Pattern::Churn: return i%100==0;
    case Pattern::Sparse: case Pattern::NewSparse: return i%10==0;
    case Pattern::Third: return i<d.count/3;
    case Pattern::Stride3: return i%3==0;
    case Pattern::Half: return i<d.count/2;
    case Pattern::Stride2: return i%2==0;
    case Pattern::Busy: return i<d.count*9/10;
    case Pattern::Full: case Pattern::NewDense: return true;
    case Pattern::TinyPrefix: return i<2 || i%10==0;
    case Pattern::Hole: return i!=d.count/2;
    case Pattern::Random: return random()%4==0;
    case Pattern::HotSingle: return d.base==domains[2].base && i%10==0;
    default: return false;
    }
}

// Alternate before/after order. Time both captures together, excluding
// interpolation, initial high-water allocations and the reference checks.
static void CapturePatterns(unsigned seed,int pairs)
{
    Tower::ready=true; LoadingWorld=0; EnableMainRender=1;
    std::array<Pattern,int(Pattern::Count)> order;
    for (int i=0;i<int(order.size());++i) order[i]=Pattern(i);
    std::mt19937 shuffle(seed);
    std::shuffle(order.begin(),order.end(),shuffle);
    std::puts("pattern,active,pair,old_us,new_us");
    for (Pattern pattern:order) {
        int population=0;
        std::mt19937 random(seed);
        for (auto& d:domains) for (int i=0;i<d.count;++i)
            population+=(d.slot(i)[0]=Active(pattern,d,i,random));
        for (int i=0;i<kJointPoolSize;++i) Joints[i].NumTails=i%25;
        OldReset(); RenderFxSnapshots_Reset();
        auto step=[pattern](bool old) {
            if (pattern>=Pattern::Churn) {
                for (auto& d:domains) {
                    if (pattern==Pattern::HotSingle && &d!=&domains[2]) continue;
                    if (old) OldNew(d.slot(0)); else RenderFxSnapshots_New(d.slot(0));
                }
            }
            if (old) { OldBeginStep(); OldEndStep(); }
            else { RenderFxSnapshots_BeginStep(); RenderFxSnapshots_EndStep(); }
        };
        for (int i=0;i<3;++i) { step(true); step(false); }
        Compare(seed%41);
        const int repeats=population<100 ? 65 : population<1300 ? 18 : 6;
        for (int pair=-1;pair<pairs;++pair) {
            double us[2]{};
            for (int j:{0,1}) {
                const bool old=(pair+1+j+seed)%2;
                const auto start=std::clock();
                for (int i=0;i<repeats;++i) step(old);
                us[old]=1e6*(std::clock()-start)/CLOCKS_PER_SEC/repeats;
            }
            if (pair>=0) std::printf("%d,%d,%d,%.3f,%.3f\n",int(pattern),population,pair,us[1],us[0]);
        }
        Compare(seed%41);
    }
}

#ifdef FX_COMPARE_PAIRS
// Use the same timed loop for both implementations. Fetch the function
// pointers before the clock starts so the two sides have one call site.
struct Access {
    decltype(&OldPaired) paired;
    decltype(&OldRead) read;
    decltype(&OldDrawFx) apply;
};
static double AccessCost(bool old,bool interpolate,int repeats,size_t expected)
{
    static const volatile Access methods[]={
        {RenderFxSnapshots_Paired,RenderFxSnapshots_Read,DrawFx},
        {OldPaired,OldRead,OldDrawFx}
    };
    auto paired=methods[old].paired;
    auto read=methods[old].read;
    auto apply=methods[old].apply;
    const auto start=std::clock();
    for (int i=0;i<repeats;++i) {
        if (interpolate) {
            apply(.5f);
        } else {
            size_t hits=0;
            for (int n=0;n<int(std::size(domains));++n) {
                const auto pool=RenderFxPool(n);
                RenderFxView view;
                for (int index:paired(pool)) hits+=read(pool,index,view);
            }
            assert(hits==expected);
        }
    }
    return 1.e6*(std::clock()-start)/CLOCKS_PER_SEC/repeats;
}
#endif

// Synthetic slot layouts. Entries are active count, fixed prefix and slots
// replaced between captures. The solo and crowd cases round the means
// from docs/optimization-data/fx-land.csv and do not recreate a specific game frame.
// Leave a seed-dependent distribution beyond the guaranteed prefix.
// Time both capture phases, excluding New calls and byte comparisons.
struct Population { int live, prefix, created; };
static void Occupancy(unsigned seed,int pairs,bool access)
{
    static constexpr Population profiles[][std::size(domains)]={
        // Empty, sparse churn, solo, crowded, full, full with churn, particles.
        {},
        {{10,1,1},{20,1,1},{60,1,1},{1,1,1},{1,1,1},{1,1,1},{1,1,1}},
        {{61,28,5},{108,11,8},{547,14,15},{5,5,0},{},{2,1,0},{}},
        {{200,152,21},{712,251,241},{2650,481,182},{5,5,0},{10,10,0},{8,6,0},{}},
        {{1000,1000,0},{2000,2000,0},{6000,6000,0},{5,5,0},{10,10,0},{100,100,0},{100,100,0}},
        {{1000,1000,21},{2000,2000,241},{6000,6000,182},{5,5,0},{10,10,0},{100,100,0},{100,100,0}},
        {{},{},{600,12,1},{},{},{},{}},
        {{1000,1000,0},{},{},{},{},{},{}},
        {{},{2000,2000,0},{},{},{},{},{}},
        {{},{},{6000,6000,0},{},{},{},{}},
    };
    std::mt19937 rng(seed);
    Tower::ready=true; LoadingWorld=0; EnableMainRender=1;
    std::array<int,std::size(profiles)> order;
    for (int i=0;i<int(order.size());++i) order[i]=i;
    std::shuffle(order.begin(),order.end(),rng);
    std::puts("pattern,active,pair,old_us,new_us");
    for (int id:order) {
        std::vector<void*> replace;
        int active=0;
        for (int k=0;k<int(std::size(domains));++k) {
            auto& d=domains[k];
            const auto p=profiles[id][k];
            assert(p.prefix<=p.live && p.live<=d.count && p.created<=p.live);
            std::vector<int> indices;
            for (int i=0;i<d.count;++i) {
                d.slot(i)[0]=0;
                indices.push_back(i);
            }
            std::shuffle(indices.begin()+p.prefix,indices.end(),rng);
            indices.resize(p.live);
            std::shuffle(indices.begin(),indices.end(),rng);
            for (int i:indices) d.slot(i)[0]=1;
            for (int i=0;i<p.created;++i) replace.push_back(d.slot(indices[i]));
            active+=p.live;
        }
        if (access) {
            for (auto& d:domains) for (int i=0;i<d.count;++i) {
                if (!d.slot(i)[0]) continue;
                for (int j=2;j<=7;++j) d.slot(i)[j]=static_cast<unsigned char>(rng());
            }
            for (auto& joint:Joints) joint.NumTails=12;
        }
        OldReset(); RenderFxSnapshots_Reset();
        auto stamp=[]() {
#ifdef FX_MEDIAN
            timespec t;
            if (clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t)) std::abort();
            return static_cast<long long>(t.tv_sec)*1000000000LL+t.tv_nsec;
#else
            return std::clock();
#endif
        };
        auto step=[&](bool old) {
            const auto start=stamp();
            if (old) OldBeginStep(); else RenderFxSnapshots_BeginStep();
            const auto mid=stamp();
            for (auto* slot:replace) {
                if (old) OldNew(slot); else RenderFxSnapshots_New(slot);
            }
            const auto resume=stamp();
            if (old) OldEndStep(); else RenderFxSnapshots_EndStep();
            return mid-start+(stamp()-resume);
        };
        for (int i=0;i<3;++i) { step(true); step(false); }
        Compare(seed%41);
#ifdef FX_COMPARE_PAIRS
        if (access) {
            if (active==0) continue;
            // Patterns 1..9 measure validated lookups. 11..19 run ApplyFx
            // on the same static payloads (including NumTails=12).
            for (int task=0;task<2;++task) {
                int repeats=(30000/active+1);
                if (task) repeats=(3800/active+1);
                for (int pair=0;pair<pairs;++pair) {
                    double us[2]{};
                    for (int j:{0,1}) {
                        const bool old=(pair+j+seed)%2;
                        us[old]=AccessCost(old,task!=0,repeats,active-replace.size());
                    }
                    std::printf("%d,%d,%d,%.4f,%.4f\n",10*task+id,active,pair,us[1],us[0]);
                }
            }
            Compare(seed%41);
            continue;
        }
#endif
        for (int pair=0;pair<pairs;++pair) {
            double us[2]{};
#ifdef FX_MEDIAN
            constexpr int count=13;
            long long costs[2][count];
            for (int i=0;i<count;++i) for (int j:{0,1}) {
                const bool old=(i+pair+j+seed)%2;
                costs[old][i]=step(old);
            }
            for (int version:{0,1}) {
                auto& values=costs[version];
                std::sort(values,values+count);
                us[version]=values[count/2]*1.e-3;
            }
#else
            const int repeats=active<100?30:active<1000?12:active<4000?5:3;
            for (int j:{0,1}) {
                const bool old=(pair+j+seed)%2;
                std::clock_t cpu=0;
                for (int i=0;i<repeats;++i) cpu+=step(old);
                us[old]=1e6*cpu/CLOCKS_PER_SEC/repeats;
            }
#endif
            std::printf("%d,%d,%d,%.3f,%.3f\n",id,active,pair,us[1],us[0]);
        }
        Compare(seed%41);
    }
}

static void Benchmark(int stride,bool longTails=false)
{
    int population=0;
    for (auto& d:domains) for (int i=0;i<d.count;++i)
        population+=(d.slot(i)[0]=stride>0 && i%stride==0);
    if (longTails) for (auto& joint:Joints) joint.NumTails=25;
    Tower::ready=true;
    LoadingWorld=0;
    EnableMainRender=1;
    OldReset();
    RenderFxSnapshots_Reset();
    for (int capture:{1,0}) {
        std::array<double,11> a,b;
        const int repeats=stride==1 ? 20 : 200;
        for (int batch=-1;batch<11;++batch) for (int j:{0,1}) {
            const bool old=(batch+1+j)%2;
            const auto start=std::clock();
            for (int i=0;i<repeats;++i) {
                if (capture) {
                    if (old) { OldBeginStep(); OldEndStep(); }
                    else { RenderFxSnapshots_BeginStep(); RenderFxSnapshots_EndStep(); }
                } else (old ? OldDrawFx : DrawFx)(0.5f);
            }
            if (batch>=0) (old?a:b)[batch]=1e6*(std::clock()-start)/CLOCKS_PER_SEC/repeats;
        }
        std::sort(a.begin(),a.end());
        std::sort(b.begin(),b.end());
        std::printf("%s live=%d median CPU us %.3f -> %.3f\n", longTails ? (capture?"capture25":"apply25") : (capture?"capture":"apply"),population,a[5],b[5]);
    }
}
int main(int argc,char** argv)
{
    std::FILE* samples=nullptr;
#ifdef FX_SAMPLE_STEPS
    assert(argc==8);
    samples=std::fopen(argv[7],"wx");
    if (!samples) { std::perror(argv[7]); return 2; }
#ifdef FX_PROFILE_PHASES
    if (!std::strcmp(argv[3],"ramp")) {
        const int status=RampSamples(samples,std::strtoul(argv[2],nullptr,10),
                                     std::atoi(argv[5]),std::atoi(argv[6]));
        return std::fclose(samples) ? 2 : status;
    }
    if (!std::strcmp(argv[3],"cold")) {
        const int status=ColdSamples(samples,std::strtoul(argv[2],nullptr,10),
                                     std::atoi(argv[5]),std::atoi(argv[6]));
        return std::fclose(samples) ? 2 : status;
    }
#endif
    if (std::fputs("step,elapsed_s,process_cpu_s,cpu_us,wall_us,rss_kib",samples)<0) return 2;
#ifdef FX_PROFILE_PHASES
    if (std::fputs(",occupied",samples)<0) return 2;
    for (const auto* name:labels)
        if (std::fprintf(samples,",%s_us,%s_calls,%s_bytes",name,name,name)<0) return 2;
#endif
#ifdef FX_DIAGNOSTICS
    if (std::fputs(",minflt,majflt,nvcsw,nivcsw",samples)<0) return 2;
    for (const auto* name:labels)
        if (std::fprintf(samples,",%s_wall_us,%s_nivcsw",name,name)<0) return 2;
#endif
    if (std::fputc('\n',samples)==EOF) return 2;
#else
    assert(argc>=5 && argc<=7);
#endif
    CheckPresentationFields();
    CheckDenseTransitions();
    CheckHistoryBoundaries();
    CheckSameIdentityReuse();
    CheckInterruptedSteps();
    Replay(std::atoi(argv[1]),std::strtoul(argv[2],nullptr,10),std::atoi(argv[4]),
           !std::strcmp(argv[3],"saturated"),argc>=7 ? std::atoi(argv[6]) : 0,samples);
    if (samples && std::fclose(samples)) return 2;
    const int pairs=argc>=6 ? std::atoi(argv[5]) : 0;
    const bool access=!std::strcmp(argv[3],"access");
    if (access || !std::strcmp(argv[3],"occupancy"))
        Occupancy(std::strtoul(argv[2],nullptr,10),pairs,access);
    else if (pairs>0) CapturePatterns(std::strtoul(argv[2],nullptr,10),pairs);
    if (!std::strcmp(argv[3],"bench")) {
        for (int stride:{0,100,10,1}) Benchmark(stride);
        for (int stride:{100,10,1}) Benchmark(stride,true);
    }
}
