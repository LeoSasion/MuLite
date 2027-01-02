#pragma once
// Included only by the Linux paced replay in derived_state.cpp. Assertion,
// mutation and history checks belong to the step, not capture or restore.
#ifdef NDEBUG
#error The replay needs assertions
#endif
#include <chrono>
#include <thread>
#include <sys/resource.h>
#include <unistd.h>

static long ResidentKiB()
{
    auto* stats = std::fopen("/proc/self/statm","r");
    long pages = 0;
    if (!stats || std::fscanf(stats,"%*d %ld",&pages)!=1) std::abort();
    std::fclose(stats);
    return pages*sysconf(_SC_PAGESIZE)/1024;
}

static void ReplayDerived(int steps, int interval)
{
    using Clock = std::chrono::steady_clock;
    static PARTICLE expected[kParticlePoolSize];
    static JOINT jointState[kJointPoolSize];
    std::mt19937 random(4517);
    std::srand(4517);
    OBJECT node{};
    vec34_t bones[2]{};
    node.BoneMatrices = bones;
    SceneObjects::Register(&node);
    SceneObjects::RegisterBones(&node,bones,sizeof(bones));
    std::puts("step,profile,live,births,reused,reset,globals,generation,paired,capture_ns,restore_ns,step_cpu_ns,step_wall_ns,rss_kib,peak_kib,minflt,majflt,nvcsw,nivcsw");
    for (int t=1; t<=steps; ++t) {
        if (t>1) std::this_thread::sleep_for(std::chrono::milliseconds(interval));
        rusage prior{};
        if (getrusage(RUSAGE_SELF,&prior)) std::abort();
        const auto start = Clock::now();
        const auto cpu = NowNs();
        const int profile = ((t-1)/3)%std::size(loads);
        const auto& load = loads[profile];
        const int live = PopulateFrame(load,((t-1)/3)*7919u);
        const bool reset = t%83==0, globals = t%29==0, generation = t%23==0;
        for (auto& p : Particles) p.Scale = float(t);
        RenderFxSnapshots_BeginStep();
        for (auto& p : Particles) if (p.Live) p.Scale = float(t+1);
        RenderFxSnapshots_EndStep();
        int paired = 0;
        for (int i=0; i<kParticlePoolSize; ++i) {
            RenderFxView v;
            const auto& p = Particles[i];
            assert(RenderFxSnapshots_Read(RenderFxPool::Particles,i,v)==bool(p.Live));
            if (!p.Live) continue;
            assert(v.bytes==sizeof(p) && !std::memcmp(v.current,&p,sizeof(p)));
            if (v.continuous) {
                ++paired;
                PARTICLE prior;
                std::memcpy(&prior,&p,sizeof(prior));
                prior.Scale = float(t);
                assert(!std::memcmp(v.previous,&prior,sizeof(prior)));
            } else assert(v.previous==v.current);
        }
        assert(paired==int(RenderFxSnapshots_Paired(RenderFxPool::Particles).size()));
        std::memcpy(expected,Particles,sizeof(expected));
        std::memcpy(jointState,Joints,sizeof(jointState));
        node.Scale = bones[0][0][0] = ObjectSelect_Angle = AsModel(Models)->BodyScale = 1;
        if (load.actors) characters[load.actors-1].Object.Scale = 1;
        if (load.items) AsObject(Items+(load.items-1)*GROUND_ITEM_STRIDE+72)->Scale = 1;
        const auto before = NowNs();
        RenderDerivedState_Begin();
        RenderDerivedState_SaveObject(&node);
        const auto captured = NowNs();
        for (auto& p : Particles) if (p.Live) p.Scale = -2;
        for (auto& j : Joints) if (j.Live) j.Scale = -3;
        if (load.actors) characters[load.actors-1].Object.Scale = 4;
        if (load.items) AsObject(Items+(load.items-1)*GROUND_ITEM_STRIDE+72)->Scale = 4;
        if (generation) {
            SceneObjects::Unregister(&node);
            SceneObjects::Register(&node);
            SceneObjects::RegisterBones(&node,bones,sizeof(bones));
        }
        if (globals) RenderDerivedState_Forget(nullptr);
        node.Scale = bones[0][0][0] = ObjectSelect_Angle = AsModel(Models)->BodyScale = 4;
        RenderDerivedState_SaveObject(&node);
        const int births = 1+int(random()%64), offset = int(random()%kParticlePoolSize);
        int reused = 0;
        for (int k=0; k<births; ++k) {
            const int i = (offset+73*k)%kParticlePoolSize;
            auto& p = Particles[i];
            const bool wasLive = p.Live;
            reused += int(wasLive);
            p.Live = 0;
            g_ParticleFreeHint = i;
            Spawn(i);
            RenderFxView v;
            assert(RenderFxSnapshots_Owner(&p,v) && !v.continuous);
            p.Scale = wasLive ? 6:7;
            RenderDerivedState_SaveFx(&p,sizeof(p),false);
            // A reused key stays invalid. A previously empty slot can
            // now be captured normally. Both must end up with scale 7.
            p.Scale = wasLive ? 7:8;
            std::memcpy(&expected[i],&p,sizeof(p));
            expected[i].Scale = 7;
        }
        if (reset) {
            RenderFxSnapshots_Reset();
            std::memcpy(expected,Particles,sizeof(expected));
            std::memcpy(jointState,Joints,sizeof(jointState));
        }
        const auto restore = NowNs();
        RenderDerivedState_End();
        const auto done = NowNs();
        assert(!std::memcmp(Particles,expected,sizeof(expected)));
        assert(!std::memcmp(Joints,jointState,sizeof(jointState)));
        assert(node.Scale==(reset||generation ? 4:1) && bones[0][0][0]==node.Scale);
        assert(ObjectSelect_Angle==(reset||globals ? 4:1));
        assert(AsModel(Models)->BodyScale==ObjectSelect_Angle);
        if (load.actors) assert(characters[load.actors-1].Object.Scale==(reset ? 4:1));
        if (load.items) assert(AsObject(Items+(load.items-1)*GROUND_ITEM_STRIDE+72)->Scale==(reset ? 4:1));
        const auto spent = NowNs()-cpu;
        const auto wall = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count();
        rusage usage{};
        if (getrusage(RUSAGE_SELF,&usage)) std::abort();
        std::printf("%d,%d,%d,%d,%d,%d,%d,%d,%d,%lld,%lld,%lld,%lld,%ld,%ld,%ld,%ld,%ld,%ld\n",
            t,profile,live,births,reused,int(reset),int(globals),int(generation),paired,
            captured-before,done-restore,spent,static_cast<long long>(wall),ResidentKiB(),usage.ru_maxrss,
            usage.ru_minflt-prior.ru_minflt,usage.ru_majflt-prior.ru_majflt,
            usage.ru_nvcsw-prior.ru_nvcsw,usage.ru_nivcsw-prior.ru_nivcsw);
        std::fflush(stdout);
    }
    SceneObjects::Unregister(&node);
}
