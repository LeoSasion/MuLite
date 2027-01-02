// Run the actual derived-state guard, FX generations, particle allocation,
// slot reuse hooks and bone registry without a display or server.
#include "stdafx.h"
#include "game/frame/RenderDerivedState.h"
#include "game/frame/RenderFxSnapshots.h"
#include "game/frame/RenderSnapshots.h"
#include "render/ResourceTables.h"
#include "scenes/ObjectRegistry.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <cstring>
#include <algorithm>
#include <array>
#include <numeric>
#include <random>

int SceneFlag = 5;
#ifdef MU_CAPTURE_PROFILE
#include "derived_profile.h"
#else
namespace RenderProfile {
InterpolationScope::InterpolationScope(InterpolationWork w):work(w),measured(false) {}
InterpolationScope::~InterpolationScope() = default;
}
#endif
extern "C" { BYTE OffsetInventoryItems[64 * 0x44]{}; }
void Equipment_Invalidate(const void*) {}
void ItemDrop_SetupRenderRef(BYTE*) { std::abort(); }
void Vector_AddRotated(float*,float*,float*) { std::abort(); }
void Matrix_BuildFromEuler(float*,float*) { std::abort(); }
float* Vector_Rotate(float*,float*,float*) { std::abort(); }
HRESULT PlayBuffer(int,const OBJECT*,BOOL) { std::abort(); }

static CHARACTER characters[400]{};
static float origin[3] = {30,40,50}, angle[3]{}, light[3] = {1,1,1};
static void Spawn(int index)
{
    const int slot = Particle_Spawn(BITMAP_SMOKE, origin, angle, light, 10, 1.f, 0);
    assert(slot == index && Particles[slot].Live);
}

static void CheckReuse()
{
    auto& actor = characters[399];
    auto& effect = Effects[900];
    auto& item = *AsObject(Items + 999 * GROUND_ITEM_STRIDE + 72);
    actor.Object.Live = effect.Live = item.Live = 1;
    vec34_t effectBones[3]{}, nodeBones[3]{};
    effect.BoneMatrices = effectBones;
    SceneObjects::RegisterBones(&effect, effectBones, sizeof(effectBones));
    OBJECT node{};
    node.BoneMatrices = nodeBones;
    SceneObjects::Register(&node);
    SceneObjects::RegisterBones(&node, nodeBones, sizeof(nodeBones));
    Joints[5].Live = 1;
    Spawn(0);
    for (int i = 0; i < 2; ++i) {
        RenderFxSnapshots_BeginStep();
        RenderFxSnapshots_EndStep();
    }
    RenderFxView view;
    assert(RenderFxSnapshots_Owner(Particles,view) && view.continuous);
    RenderDerivedState_Begin();
    RenderDerivedState_SaveObject(&node);
    nodeBones[0][0][0] = node.Scale = Joints[5].Scale = 4;
    RenderDerivedState_SaveObject(&node);
    RenderDerivedState_SaveFx(&Joints[5], sizeof(JOINT), false);
    Spawn(1); // absent during capture
    RenderDerivedState_SaveFx(&Particles[1], sizeof(PARTICLE), false);
    Particles[1].Scale = 3; // the earlier miss must not consume a future save
    Particles[0].Live = 0;
    g_ParticleFreeHint = 0;
    Spawn(0); // reallocated with the exact same type, subtype and owner
    assert(RenderFxSnapshots_Owner(Particles,view) && !view.continuous);
    Particles[0].Scale = 8;
    RenderFxSnapshots_New(&effect);
    RenderFxSnapshots_New(&effect);
    effect.Scale = effectBones[0][0][0] = 6;
    RenderDerivedState_SaveFx(&effect, sizeof(effect), true);
    effect.Scale = effectBones[0][0][0] = 7;
    RenderSnapshots_NewCharacter(&actor);
    RenderSnapshots_NewItem(999);
    actor.Object.Scale = item.Scale = ObjectSelect_Angle = 9;
    AsModel(Models)->BodyScale = 9;
    RenderDerivedState_End();
    assert(Particles[1].Live && Particles[1].Scale == 1 && Particles[0].Scale == 8);
    assert(effect.Scale == 7 && effectBones[0][0][0] == 7);
    assert(actor.Object.Scale == 9 && item.Scale == 9 && ObjectSelect_Angle == 0);
    assert(AsModel(Models)->BodyScale == 0);
    assert(node.Scale == 0 && nodeBones[0][0][0] == 0 && Joints[5].Scale == 0);

    RenderDerivedState_Begin();
    RenderDerivedState_SaveObject(&node);
    SceneObjects::Unregister(&node);
    SceneObjects::Register(&node);
    node.Scale = nodeBones[0][0][0] = 11;
    SceneObjects::UnregisterBones(&effect);
    effect.Scale = effectBones[0][0][0] = 12;
    RenderDerivedState_Forget(nullptr); // invalidates the ownerless globals
    ObjectSelect_Angle = AsModel(Models)->BodyScale = 13;
    RenderDerivedState_End();
    assert(node.Scale == 11 && nodeBones[0][0][0] == 11);
    assert(effect.Scale == 7 && effectBones[0][0][0] == 12 && ObjectSelect_Angle == 13);
    assert(AsModel(Models)->BodyScale == 13);
    SceneObjects::Unregister(&node);
    SceneObjects::UnregisterBones(&node);
    RenderDerivedState_Begin();
    RenderFxSnapshots_Reset();
    effect.Scale = 14;
    RenderDerivedState_End();
    assert(effect.Scale == 14);
}

static void CheckGrowth()
{
    // Cross every pointer-table growth threshold, then reuse sparsely.
    for (int count : {126, 254, 510, 1022, 2046, 4094, kParticlePoolSize, 53}) {
        for (int i = 0; i < kParticlePoolSize; ++i) {
            Particles[i].Live = i < count;
            Particles[i].Scale = 1;
        }
        RenderDerivedState_Begin();
        for (int i = 0; i < kParticlePoolSize; ++i) {
            auto& p = Particles[i];
            if (i % 5 == 1) RenderFxSnapshots_New(&p);
            p.Scale = 2;
        }
        RenderDerivedState_End();
        for (int i = 0; i < kParticlePoolSize; ++i)
            assert(Particles[i].Scale == (i >= count || i % 5 == 1 ? 2 : 1));
    }
}

// Deferred captures need not have equal sizes. Retiring any subset,
// including the first entry, must not shift the copies that follow.
static void CheckBlockOrder()
{
    static BYTE payload[257][257];
    for (int pass=0;pass<4;++pass) {
        RenderDerivedState_Begin();
        for (int i=0;i<257;++i) {
            const int size=1+(i*37+pass)%257;
            std::memset(payload[i],0x51,sizeof(payload[i]));
            RenderDerivedState_SaveFx(payload[i],size,false);
            std::memset(payload[i],0x26,sizeof(payload[i]));
            if ((i+pass)%3==0) RenderDerivedState_Forget(payload[i]);
            RenderDerivedState_SaveFx(payload[i],sizeof(payload[i]),false);
        }
        // Jump both ways after growth. Repeat an invalidation and attempt
        // another capture at the same address before restoring the frame.
        for (int k=0;k<257;++k) {
            const int i=(k*173+pass)%257;
            if ((i+pass)%5!=0) continue;
            RenderDerivedState_Forget(payload[i]);
            RenderDerivedState_Forget(payload[i]);
            RenderDerivedState_SaveFx(payload[i],sizeof(payload[i]),false);
            std::memset(payload[i],0x39,sizeof(payload[i]));
        }
        RenderDerivedState_End();
        for (int i=0;i<257;++i) for (int j=0;j<257;++j) {
            if ((i+pass)%5==0) {
                assert(payload[i][j]==0x39);
                continue;
            }
            const bool saved=(i+pass)%3!=0 && j<1+(i*37+pass)%257;
            assert(payload[i][j]==(saved ? 0x51 : 0x26));
        }
    }
}

// Reuse during a draw is deliberately forced here. Normal particle reclamation
// occurs on the simulation tick, before capture, and uses the fresh-slot path.
enum class Placement { Fresh, Tail, Head, Middle, Spread };
static void Measure(int live, int burst, Placement placement)
{
    for (int i = 0; i < kParticlePoolSize; ++i) Particles[i].Live = i < live;
    int slots[64]{};
    for (int i = 0; i < burst; ++i) {
        switch (placement) {
            case Placement::Fresh: slots[i] = live + i; break;
            case Placement::Tail: slots[i] = live - burst + i; break;
            case Placement::Head: slots[i] = i; break;
            case Placement::Middle: slots[i] = (live - burst)/2 + i; break;
            case Placement::Spread: slots[i] = i * (live/burst); break;
        }
    }
    auto frame = [&] {
        RenderDerivedState_Begin();
        if (placement != Placement::Fresh)
            for (int i = 0; i < burst; ++i) Particles[slots[i]].Live = 0;
        g_ParticleFreeHint = 0;
        for (int i = 0; i < burst; ++i) Spawn(slots[i]);
        RenderDerivedState_End();
        if (placement == Placement::Fresh)
            for (int i = 0; i < burst; ++i) Particles[slots[i]].Live = 0;
    };
    for (int i = 0; i < 20; ++i) frame();
    const int repeats = live > 1500 ? 150 : 500;
    const auto start = std::clock();
    for (int i = 0; i < repeats; ++i) frame();
    const double us = 1e6 * (std::clock()-start) / CLOCKS_PER_SEC / repeats;
    const char* names[] = {"new", "tail", "head", "middle", "spread"};
    std::printf("%d_%s_%d %.3f\n", live, names[static_cast<int>(placement)], burst, us);
}

#ifdef MU_NODE_CLOCK
#include <emscripten.h>
// Emscripten maps CLOCK_PROCESS_CPUTIME_ID to a monotonic wall clock.
// Use the process CPU counter with microsecond granularity on Node.
EM_JS(double, NodeCpuMicros, (), {
    const cpu = process.cpuUsage();
    return cpu.user + cpu.system;
});
static long long NowNs() { return static_cast<long long>(NodeCpuMicros())*1000; }
#else
static long long NowNs() {
    timespec t{};
    if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t)) std::abort();
    return t.tv_sec*1000000000LL+t.tv_nsec;
}

#endif

// Match the outer scope in Simulation_BeginRender for the timing replay.
static void BeginCapture()
{
#ifdef MU_CAPTURE_PROFILE
    RenderProfile::InterpolationScope measured(RenderProfile::InterpolationWork::Capture);
#endif
    RenderDerivedState_Begin();
}

// Fresh and replaced slots go through the actual particle allocator.
// Time additional misses separately. They are not part of the spawn cost.
static void SampleBurst(int live, int count, bool reuse, int round)
{
    for (int i=0;i<kParticlePoolSize;++i) Particles[i].Live=i<live;
    const int start=reuse?live-count:live;
    const auto before=NowNs();
    BeginCapture();
    if (reuse) for(int i=0;i<count;++i) Particles[start+i].Live=0;
    g_ParticleFreeHint=0;
    const auto born=NowNs();
    for(int i=0;i<count;++i) Spawn(start+i);
    const auto after=NowNs();
    if (!reuse)
        for (int i=0;i<512;++i) RenderDerivedState_Forget(Particles+live+64+i);
    const auto restore=NowNs();
    RenderDerivedState_End();
    const auto done=NowNs();
    for(int i=0;i<count;++i) assert(Particles[start+i].Live);
    if (round>=0)
        std::printf("%d,%d,%d,%d,%lld,%lld,%lld,%lld\n",live,count,int(reuse),round,
                    born-before,after-born,restore-after,done-restore);
}

// Isolate retirement order from the particle allocator, which normally
// visits free slots in increasing order. Preserve the rest of each frame.
static void SampleOrder(unsigned seed)
{
    std::mt19937 rng(seed);
    for (const int live:{128,1024,4096}) {
        std::array<int,kParticlePoolSize> slots{};
        std::iota(slots.begin(),slots.end(),0);
        for (int i=0;i<kParticlePoolSize;++i) Particles[i].Live=i<live;
        for (int round=-2;round<6;++round) {
            std::shuffle(slots.begin(),slots.begin()+live,rng);
            for (unsigned k=0;k<4;++k) {
                const unsigned order=(seed+k+round+2)%4;
                std::array<bool,kParticlePoolSize> retired{};
                int selected[64];
                for (int j=0;j<64;++j) {
                    const int index=order==0 ? live-64+j : order==1 ? live-1-j :
                                    order==2 ? slots[j] : slots[j%8];
                    selected[j]=index;
                    retired[index]=true;
                }
                for (int i=0;i<live;++i) Particles[i].Scale=1;
                const auto start=NowNs();
                BeginCapture();
                const auto captured=NowNs();
                for (int index:selected) RenderDerivedState_Forget(&Particles[index]);
                const auto forgotten=NowNs();
                for (int i=0;i<live;++i) Particles[i].Scale=2;
                const auto restore=NowNs();
                RenderDerivedState_End();
                const auto end=NowNs();
                for (int i=0;i<live;++i) assert(Particles[i].Scale==(retired[i]?2.f:1.f));
                if (round>=0)
                    std::printf("%d,%u,%d,%lld,%lld,%lld\n",live,order,round,
                                captured-start,forgotten-captured,end-restore);
            }
        }
    }
}

// The common save path runs with mixed FX and actors, including empty frames
// after full pools. Cover exact slot addresses and independent variable blocks.
static void CheckSlotKeys()
{
    for (auto& p : Particles) p.Live = 0;
    for (auto& j : Joints) j.Live = 0;
    auto& p = Particles[kParticlePoolSize-1];
    auto& j = Joints[kJointPoolSize-1];
    static std::array<unsigned char,65540> payload{};
    for (bool late : {false, true, false}) {
        p.Live = j.Live = 0;
        BeginCapture();
        auto save = [&] {
            p.Scale = 7;
            j.Scale = 5;
            RenderDerivedState_SaveFx(&p, 0, false);
            RenderDerivedState_SaveFx(&p, sizeof(p), false);
            RenderDerivedState_SaveFx(&j, sizeof(j), false);
            p.Scale = 3;
            j.Scale = 4;
        };
        if (!late) save();
        for (auto& byte : payload) {
            byte = 99;
            RenderDerivedState_SaveFx(&byte, 1, false);
            byte = 17;
        }
        if (late) save();
        // The interior address has its own capture and invalidation key.
        RenderDerivedState_SaveFx(&p.Scale, sizeof(p.Scale), false);
        p.Scale = 8;
        RenderDerivedState_Forget(&p.Scale);
        RenderDerivedState_SaveFx(&p, sizeof(p), false);
        RenderDerivedState_Forget(&j);
        RenderDerivedState_Forget(&j);
        RenderDerivedState_SaveFx(&j, sizeof(j), false);
        j.Scale = 6;
        RenderDerivedState_End();
        assert(p.Scale == 7 && j.Scale == 6);
        for (auto v : payload) assert(v == 99);
    }
}

struct FrameLoad {
    int effects, joints, particles;
    int bats=0, bugs=0, trails=0, fades=0, actors=0, items=0;
};

// The solo and crowded loads use the rounded counts from the occupancy
// fixture. Scan scattered physical slots at the same logical counts.
static constexpr FrameLoad loads[] = {
    {}, {0,0,1,0,0,0,0,1}, {10,20,60,1,1,1,1}, {61,108,547,5,0,2},
    {200,712,2650,5,10,8}, {1000,2000,6000,5,10,100,100},
    {0,0,547}, {0,0,2650}, {0,0,6000}, {0,712,0}, {0,2000,0},
    {0,0,0,0,0,0,0,400,1000}, {200,712,2650,5,10,8,0,350,100}, {0,0,600}
};

static int PopulateFrame(const FrameLoad& n, unsigned seed)
{
    int active = 0;
    auto fill = [&](void* base, int count, int stride, int live) {
        assert(live >= 0 && live <= count && std::gcd(73,count) == 1);
        for (int i=0; i<count; ++i) {
            auto* slot = static_cast<unsigned char*>(base) + i*stride;
            *slot = (i*73u+seed%count)%count < unsigned(live);
            active += *slot;
        }
        seed += 173;
    };
    fill(Effects,kEffectPoolSize,sizeof(OBJECT),n.effects);
    fill(Joints,kJointPoolSize,sizeof(JOINT),n.joints);
    fill(Particles,kParticlePoolSize,sizeof(PARTICLE),n.particles);
    fill(Boids,TowerBatCount,sizeof(OBJECT),n.bats);
    fill(Butterfles,10,sizeof(OBJECT),n.bugs);
    fill(g_RenderPool_07c608a8,100,0x2f0,n.trails);
    fill(Planes,100,sizeof(OBJECT),n.fades);
    for (int i=0; i<400; ++i) characters[i].Object.Live = i<n.actors;
    for (int i=0; i<1000; ++i) AsObject(Items+i*GROUND_ITEM_STRIDE+72)->Live = i<n.items;
    assert(active == n.effects+n.joints+n.particles+n.bats+n.bugs+n.trails+n.fades);
    return active;
}

// Only capture + restore are timed for comparison. The mutation loop has
// a separate column, so no application-side work is charged to the guard.
static void SampleMix(unsigned seed)
{
    std::mt19937 rng(seed);
    std::array<int,std::size(loads)> order;
    std::iota(order.begin(),order.end(),0);
    for (int round=-1; round<6; ++round) {
        std::shuffle(order.begin(),order.end(),rng);
        for (int id : order) {
            const int live = PopulateFrame(loads[id],rng());
            const auto start = NowNs();
            BeginCapture();
            const auto captured = NowNs();
            for (auto& p : Particles) if (p.Live) p.Scale = 2;
            for (auto& j : Joints) if (j.Live) j.Scale = 3;
            const auto restore = NowNs();
            RenderDerivedState_End();
            const auto end = NowNs();
            for (auto& p : Particles) if (p.Live) assert(p.Scale == 0);
            for (auto& j : Joints) if (j.Live) assert(j.Scale == 0);
            if (round>=0) std::printf("%d,%d,%d,%lld,%lld,%lld\n",id,live,round,
                                      captured-start,restore-captured,end-restore);
        }
    }
}

#ifdef MU_DERIVED_SOAK
#include "derived_soak.h"
#endif

int main(int argc, char** argv)
{
    Tower::ready = true;
    EnableMainRender = 1;
    CharactersClient = reinterpret_cast<std::uintptr_t>(characters);
    Models = reinterpret_cast<std::uintptr_t>(ResourceTables::ModelBase());
#ifdef MU_CAPTURE_PROFILE
    RenderProfile::active = bool(MU_CAPTURE_PROFILE);
    if (argc == 1) CheckCaptureScopes();
#endif
#ifdef MU_DERIVED_SOAK
    if (argc == 4 && !std::strcmp(argv[1],"soak")) {
        ReplayDerived(std::atoi(argv[2]),std::atoi(argv[3]));
        return 0;
    }
#endif
    if (argc == 3 && !std::strcmp(argv[1],"mix")) {
        SampleMix(std::strtoul(argv[2],nullptr,10));
    } else if (argc == 3 && !std::strcmp(argv[1],"order")) {
        SampleOrder(std::strtoul(argv[2],nullptr,10));
    } else if (argc == 3 && !std::strcmp(argv[1],"burst")) {
        const int offset=std::atoi(argv[2]);
        for (int live:{128,1024,4096}) {
            for(int r=-2;r<6;++r) for(int k=0;k<4;++k){
                const int phase=(offset+r+k+4)%4;
                SampleBurst(live,phase>=2?64:16,phase%2,r);
            }
        }
    } else if (argc > 1) {
        for (int n : {128,1024,4096}) {
            for (int burst : {0,1,16,64}) Measure(n, burst, Placement::Fresh);
            for (auto position : {Placement::Tail, Placement::Head, Placement::Middle, Placement::Spread})
                Measure(n, 16, position);
        }
    } else {
        CheckReuse();
        CheckGrowth();
        CheckBlockOrder();
        CheckSlotKeys();
        std::puts("PASS fresh and reused slots, generations, bones, duplicates, growth, variable blocks, globals and reload");
    }
    return 0;
}
