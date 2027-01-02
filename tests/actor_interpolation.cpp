// CPU replay of the shipping character, part and ground-item presentation.
// No graphics context. All fixture pointers in serialized pool bytes stay null.
#include "stdafx.h"
#include "game/frame/RenderInterpolation.h"
#include "game/frame/RenderSnapshots.h"
#include "game/frame/RenderDerivedState.h"
#include "game/terrain/Tower.h"
#include "render/RenderProfile.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#ifdef ACTOR_COMPARE_MEDIAN
#include <algorithm>
#include <time.h>
#endif
#ifdef ACTOR_SOAK
#include <chrono>
#include <thread>
#include <unistd.h>
#endif

int SceneFlag=5;
extern "C" { BYTE OffsetInventoryItems[64 * 0x44]{}; }
void ClothPresentation_BeginStep() {}
void Equipment_Invalidate(const void*) {}
bool Simulation_ReadCameraPose(RenderCameraPose&) { return false; }
namespace RenderProfile {
InterpolationScope::InterpolationScope(InterpolationWork w):work(w),measured(false) {}
InterpolationScope::~InterpolationScope() = default;
}

namespace {
CHARACTER people[400]{};
struct Profile { int actors, parts, items; };
constexpr Profile profiles[]={{0,0,0},{1,0,0},{1,5,1},{17,8,24},{100,11,100},{400,11,1000}};
CHARACTER& Actor(int i) {
    return i==400 ? *reinterpret_cast<CHARACTER*>(CharacterView) : people[i];
}
OBJECT& Item(int i) { return *AsObject(Items+i*GROUND_ITEM_STRIDE+72); }
PART_t& Piece(CHARACTER& c,int i) {
    if (i<6) return c.BodyPart[i];
    if (i<8) return c.Weapon[i-6];
    if (i==8) return c.Wing;
    return i==9 ? c.Helper : c.Flag;
}

void State(Profile p,int tick,bool before,bool view) {
    for (int i=0;i<=400;++i) {
        auto& c=Actor(i);
        auto& o=c.Object;
        o.Live=i==400 ? view : (399-i)*37%400<p.actors;
        if (!o.Live) continue;
        c.Key=1000+i;
        o.Type=390;
        o.Teleport=0;
        o.Position[0]=i*9.f+tick*.5f;
        o.Position[1]=i*.375f;
        o.Angle[0]=before ? 359.f : 1.f;
        o.HeadAngle[1]=before ? -181.f : 190.f;
        o.AnimationFrame=float(tick%13)*.25f;
        o.PriorAnimationFrame=float(tick%13)/8.f;
        o.Scale=.8f+float(tick%3)*.1f;
        o.Alpha=.5f+float(tick%2)*.5f;
        for (int j=0;j<11;++j) {
            auto& part=Piece(c,j);
            part.Type=(j+i)%11<p.parts ? 900+j : -1;
            part.LinkBone=7+j;
            part.Level=3;
            part.Option1=9;
            part.CurrentAction=3;
            part.PriorAction=2;
            part.AnimationFrame=before ? .75f : 1.5f;
            part.PriorAnimationFrame=before ? .25f : 1.f;
        }
    }
    for (int i=0;i<1000;++i) {
        auto& o=Item(i);
        o.Live=(999-i)*37%1000<p.items;
        if (!o.Live) continue;
        o.Type=409;
        o.Position[2]=float(i)+tick*.25f;
        o.Angle[2]=before ? 370.f : -10.f;
        o.Alpha=before ? .25f : .75f;
    }
}

void Step(Profile p,int n,bool edge) {
    Tower::ready=true;
    State(p,n*2,true,edge);
    RenderSnapshots_BeginStep();
    State(p,n*2+1,false,edge);
    if (edge) {
        // Distinct transitions in each slot. Reuse with unchanged identity
        // both inside the step and between publication and draw.
        for (int i=0;i<=400;++i) {
            auto& c=Actor(i);
            if (!c.Object.Live) continue;
            switch ((i+n)%13) {
            case 1: ++c.Key; break;
            case 2: c.Object.Teleport=1; break;
            case 3: c.Object.Teleport=2; break;
            case 4: c.Object.Teleport=3; break;
            case 5: c.Object.Position[0]+=399.5f; break;
            case 6: c.Object.Position[0]+=400.5f; break;
            case 7: RenderSnapshots_NewCharacter(&c); break;
            default: break;
            }
            for (int j=0;j<11;++j) {
                auto& part=Piece(c,j);
                switch ((i+j+n)%17) {
                case 0: part.Type=-1; break;
                case 1: ++part.Level; break;
                case 2: ++part.Option1; break;
                case 3: ++part.LinkBone; break;
                case 4: ++part.CurrentAction; break;
                case 5: ++part.PriorAction; break;
                case 6: part.AnimationFrame=.125f; break;
                case 7: part.PriorAnimationFrame=-0.f; break;
                case 8: part.AnimationFrame=.875f; break;
                case 9: ++part.Type; break;
                default: break;
                }
            }
        }
        if (n%4==3) RenderSnapshots_NewItem(999);
    }
    RenderSnapshots_EndStep();
    if (!edge) return;
    if (n%7==1) RenderSnapshots_NewCharacter(&people[399]);
    if (n%9==1) RenderSnapshots_NewItem(999);
    if (n%11==2) Piece(Actor(400),10).Type=-1;
    if (n%11==3) Piece(Actor(400),7).Level^=1;
    if (n%13==9) Tower::ready=false;
    if (n%17==6) {
        people[399].Object.Live=0;
        Item(999).Live=0;
    }
    if (n%17==7) {
        people[0].Object.Live=1;
        Item(0).Live=1;
    }
}

template<class T> void Write(const T& value) {
    if (std::fwrite(&value,1,sizeof(value),stdout)!=sizeof(value)) std::abort();
}

void Check(int remainder,bool trace) {
    static unsigned char actors[sizeof(people)], view[sizeof(CharacterView)], items[sizeof(Items)];
    std::memcpy(actors,people,sizeof(people));
    std::memcpy(view,CharacterView,sizeof(CharacterView));
    std::memcpy(items,Items,sizeof(Items));
    RenderDerivedState_Begin();
    RenderInterpolation_Begin(remainder);
    const auto alpha=RenderSnapshots_Alpha(remainder);
    // Use the public per-piece reader as an independent oracle for a
    // batched implementation. Compare the complete visible outputs too.
    for (int i=0;i<=400;++i) {
        auto& actor=Actor(i);
        if (!actor.Object.Live) continue;
        for (int j=0;j<11;++j) {
            const auto& part=Piece(actor,j);
            RenderPosePair pair;
            const bool present=RenderSnapshots_Part(i,j,RenderInterpolation_MaxDisplacement,pair);
            assert(present==(part.Type!=-1));
            if (!present) continue;
            const auto pose=RenderSnapshots_Interpolate(pair,alpha);
            assert(!std::memcmp(&pose.animationFrame,&part.AnimationFrame,sizeof(float)));
            assert(!std::memcmp(&pose.priorAnimationFrame,&part.PriorAnimationFrame,sizeof(float)));
        }
        if (trace) Write(actor);
    }
    if (trace) for (int i=0;i<1000;++i) if (Item(i).Live) Write(Item(i));
    RenderInterpolation_End();
    RenderDerivedState_End();
    assert(!std::memcmp(actors,people,sizeof(people)));
    assert(!std::memcmp(view,CharacterView,sizeof(CharacterView)));
    assert(!std::memcmp(items,Items,sizeof(Items)));
}

// Keep the part's identity stable. Only the owner can veto interpolation.
// The pair crosses key 1 exactly halfway through the step.
void CheckOwnerChanges() {
    auto& actor=Actor(399);
    auto& part=Piece(actor,0);
    auto state=[&](bool before) {
        State({1,11,0},before ? 0 : 1,before,false);
        actor.Object.Teleport=3;
        if (!before) part.AnimationFrame=1.25f;
    };
    for (int tick=0;tick<2;++tick) {
        state(true);
        RenderSnapshots_BeginStep();
        state(false);
        RenderSnapshots_EndStep();
    }
    RenderPosePair pair;
    assert(RenderSnapshots_Part(399,0,RenderInterpolation_MaxDisplacement,pair) && pair.continuous);
    for (int n:{19,20,21}) {
        const auto pose=RenderSnapshots_Interpolate(pair,RenderSnapshots_Alpha(n));
        assert(pose.priorAnimationFrame==(n<20 ? .25f : 1.f));
        Check(n,true);
    }
    ++actor.Object.Type;
    Check(20,true);
    --actor.Object.Type;
    for (int fade:{1,2}) {
        actor.Object.Teleport=fade;
        Check(20,true);
    }
}

// Change the live animation after publication so a read of live fields is
// distinguishable from a snap to the published frame. Include the prior
// key as well as the fractional frame in both paths.
void CheckPublishedParts() {
    auto& actor=Actor(399);
    auto& part=Piece(actor,0);
    auto read=[](bool continuous,float previous,float current,float prior) {
        RenderPosePair pair;
        assert(RenderSnapshots_Part(399,0,RenderInterpolation_MaxDisplacement,pair));
        assert(pair.continuous==continuous && pair.previous.animationFrame==previous);
        assert(pair.current.animationFrame==current && pair.current.priorAnimationFrame==prior);
        Check(20,true);
    };
    Tower::ready=true;
    for (int tick=0;tick<2;++tick) Step({1,11,0},tick,false);
    part.AnimationFrame=7.5f;
    part.PriorAnimationFrame=6.f;
    read(true,.75f,1.5f,1.f);
    actor.Object.Teleport=1;
    read(false,.75f,1.5f,1.f);
    actor.Object.Teleport=0;
    ++actor.Object.Type;
    read(false,.75f,1.5f,1.f);
    --actor.Object.Type;
    auto replace=[&](auto& field) {
        ++field;
        read(false,7.5f,7.5f,6.f);
        --field;
    };
    replace(part.Type);
    replace(part.Level);
    replace(part.Option1);
    replace(part.LinkBone);
    replace(actor.Key);
    replace(SceneFlag);
    RenderSnapshots_NewCharacter(&actor);
    read(false,7.5f,7.5f,6.f);

    // The latest Begin supplies the pose. A later End may preserve
    // continuity but cannot restore it after an identity change.
    Step({1,11,0},2,false);
    RenderSnapshots_BeginStep();
    part.AnimationFrame=.5f;
    part.PriorAnimationFrame=.25f;
    RenderSnapshots_BeginStep();
    part.AnimationFrame=1.25f;
    part.PriorAnimationFrame=1.f;
    RenderSnapshots_EndStep();
    read(true,.5f,1.25f,1.f);
    part.AnimationFrame=2.f;
    RenderSnapshots_EndStep();
    read(true,.5f,2.f,1.f);
    ++part.Level;
    RenderSnapshots_EndStep();
    read(false,.5f,2.f,1.f);
    --part.Level;
    RenderSnapshots_EndStep();
    read(false,.5f,2.f,1.f);
    const auto model=part.Type;
    part.Type=-1;
    actor.Object.AnimationFrame=3.5f;
    RenderSnapshots_BeginStep();
    part.Type=model;
    RenderSnapshots_EndStep();
    read(false,3.5f,2.f,1.f);
}

#ifdef ACTOR_SOAK
// Cost of a whole checked replay step, including the independent oracle,
// copies and exact state restoration. Exclude the idle interval.
void Soak(int count,int interval) {
    using Clock=std::chrono::steady_clock;
    const auto start=Clock::now();
    const auto process=std::clock();
    const auto page=sysconf(_SC_PAGESIZE);
    assert(page>0);
    std::puts("step,profile,elapsed_s,cpu_s,tick_us,wall_us,rss_kib");
    for (int tick=0;tick<count;++tick) {
        const int id=(tick/41)%6;
        const auto begin=Clock::now();
        const auto clock=std::clock();
        Step(profiles[id],tick,true);
        Check(tick%41,false);
        Check(40-tick%41,false);
        const auto end=std::clock();
        const auto now=Clock::now();
        long total=0,rss=0;
        auto* stat=std::fopen("/proc/self/statm","r");
        if (!stat || std::fscanf(stat,"%ld %ld",&total,&rss)!=2 || std::fclose(stat)) std::abort();
        std::printf("%d,%d,%.6f,%.6f,%.1f,%.1f,%ld\n",tick,id,
                    std::chrono::duration<double>(now-start).count(),double(end-process)/CLOCKS_PER_SEC,
                    1.e6*(end-clock)/CLOCKS_PER_SEC,1.e6*std::chrono::duration<double>(now-begin).count(),
                    page*rss/1024);
        if (std::fflush(stdout)) std::abort();
        if (tick+1<count) std::this_thread::sleep_for(std::chrono::milliseconds(interval));
    }
}
#endif

void ProfileStep(int id,int seed) {
    const Profile p=profiles[id];
    const int repeats=id==5 ? 4 : id==4 ? 12 : 28;
    Step(p,seed,false);
    Step(p,seed+1,false);
    std::clock_t capture=0,apply=0;
    for (int k=-2;k<repeats;++k) {
        const int tick=seed+3+k;
        State(p,2*tick,true,false);
        auto start=std::clock();
        RenderSnapshots_BeginStep();
        const auto mid=std::clock()-start;
        State(p,2*tick+1,false,false);
        start=std::clock();
        RenderSnapshots_EndStep();
        const auto end=std::clock()-start;
        RenderDerivedState_Begin();
        start=std::clock();
        RenderInterpolation_Begin(1+(tick*7)%39);
        const auto draw=std::clock()-start;
        RenderInterpolation_End();
        RenderDerivedState_End();
        if (k>=0) {
            capture+=mid+end;
            apply+=draw;
        }
    }
    const double us=1e6/CLOCKS_PER_SEC/repeats;
    std::printf("%d,%.4f,%.4f\n",id,capture*us,apply*us);
}
}

#ifdef ACTOR_COMPARE_APPLY
void BeforeSnapshots_BeginStep();
void BeforeSnapshots_EndStep();
void BeforeInterpolation_Begin(int);
void BeforeInterpolation_End();

namespace {
// Keep the process-CPU mean for compatibility. On a shared machine we
// can also measure individual steps at thread-clock resolution and take
// a median. The capture sample sums both phases of that same step.
#ifdef ACTOR_COMPARE_MEDIAN
constexpr int sampleCount=17;
using Stamp=long long;
Stamp Now() {
    timespec t;
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t)) std::abort();
    return static_cast<Stamp>(t.tv_sec)*1000000000LL+t.tv_nsec;
}
struct Samples {
    Stamp ticks[2][sampleCount]{};
    void Record(bool fresh,int step,Stamp cost) { ticks[fresh][step]+=cost; }
    double Micros(bool fresh,int) {
        auto& row=ticks[fresh];
        std::sort(row,row+sampleCount);
        return row[sampleCount/2]*1.e-3;
    }
};
#else
using Stamp=std::clock_t;
Stamp Now() { return std::clock(); }
struct Samples {
    Stamp ticks[2]{};
    void Record(bool fresh,int,Stamp cost) { ticks[fresh]+=cost; }
    double Micros(bool fresh,int count) const { return ticks[fresh]*(1.e6/CLOCKS_PER_SEC/count); }
};
#endif
}

// Both implementations publish against the same input and draw over the
// same live slots. The common guard restores them after each measurement.
static void CompareApply(int seed) {
    Tower::ready=true;
    for(int t=0;t<6;++t) {
        const int id=(seed+t)%6;
#ifdef ACTOR_COMPARE_MEDIAN
        const int count=sampleCount;
#else
        const int count=id==5 ? 6 : id==4 ? 12 : 24;
#endif
        const Profile p=profiles[id];
        Samples draw;
#ifdef ACTOR_COMPARE_CAPTURE
        Samples capture;
#endif
        for (int k=-3;k<count;++k) {
            int tick=seed+3+k;
            for (int phase:{0,1}) {
                State(p,tick*2+phase,!phase,false);
                for (int j:{0,1}) {
                    const bool fresh=(seed+k+t+j)&1;
#ifdef ACTOR_COMPARE_CAPTURE
                    const auto start=Now();
#endif
                    if (phase) {
                        if (fresh) RenderSnapshots_EndStep(); else BeforeSnapshots_EndStep();
                    } else {
                        if (fresh) RenderSnapshots_BeginStep(); else BeforeSnapshots_BeginStep();
                    }
#ifdef ACTOR_COMPARE_CAPTURE
                    if (k>=0) capture.Record(fresh,k,Now()-start);
#endif
                }
            }
            const int rem=1+(tick*7)%39;
            for (int j:{0,1}) {
                const bool fresh=(seed+k+t+j)&1;
                RenderDerivedState_Begin();
                const auto start=Now();
                if(fresh) RenderInterpolation_Begin(rem); else BeforeInterpolation_Begin(rem);
                const auto cost=Now()-start;
                if(fresh) RenderInterpolation_End(); else BeforeInterpolation_End();
                RenderDerivedState_End();
                if (k>=0) draw.Record(fresh,k,cost);
            }
        }
        std::printf("%d,%.4f,%.4f",id,draw.Micros(false,count),draw.Micros(true,count));
#ifdef ACTOR_COMPARE_CAPTURE
        std::printf(",%.4f,%.4f",capture.Micros(false,count),capture.Micros(true,count));
#endif
        std::putchar('\n');
    }
}
#endif

int main(int argc,char** argv) {
    EnableMainRender=1;
    LoadingWorld=0;
    CharactersClient=reinterpret_cast<std::uintptr_t>(people);
#ifdef ACTOR_SOAK
    if (argc==3) {
        Soak(std::atoi(argv[1]),std::atoi(argv[2]));
        return 0;
    }
#endif
    if (argc==2) {
        const int seed=std::atoi(argv[1]);
        assert(seed>=0 && seed<10000);
#ifdef ACTOR_COMPARE_APPLY
        CompareApply(seed);
#else
        for (int i=0;i<6;++i) ProfileStep((i+seed)%6,seed);
#endif
        return 0;
    }
    for (int n=0;n<82;++n) {
        Step(profiles[(n/3)%6],n,true);
        Check(n%41,true);
        Check(40-n%41,false);
    }
    CheckOwnerChanges();
    CheckPublishedParts();
    std::fprintf(stderr,"PASS 185 draws with 11 parts, late replacements, repeated captures and restored state\n");
}
