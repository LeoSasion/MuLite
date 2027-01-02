// 400 visible players, real shared animation tracks and CPU pose worker team.
// Input is synthetic. No renderer, server, hit resolution or network clock.
#include "stdafx.h"
#include "functions.h"
#include "globals.h"
#include "game/entity/ObjectPose.h"
#include "game/entity/PaladinCast.h"
#include "render/ResourceTables.h"
#include "render/TransformWorkers.h"
#include "platform/IFileSystem.h"
#include "model_fixture.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <cstring>
#include <fstream>
#include <thread>
#include <unistd.h>
#include <vector>
#ifdef __linux__
#include <sys/resource.h>
#endif

void CheckPoseBatchGuards(CHARACTER* actors, BMD& model, bool checkWrap);

int SceneFlag = 5;
static std::array<CHARACTER, 400> actors;
static std::array<PaladinCast::Pose, 400> casts;
namespace PaladinCast {
Pose Get(const CHARACTER* c) { return casts.at(c - actors.data()); }
}

static long residentKiB() {
    std::ifstream file("/proc/self/statm");
    long size, pages;
    return file >> size >> pages ? pages * sysconf(_SC_PAGESIZE) / 1024 : -1;
}

static void update(BMD& model, int tick) {
    static constexpr int actions[] = {3, 15, 23, 35, 40, 44, 61, 62, 67, 66, 63, 47, 78, 79, 81, 85, 129, 131};
    for (int i = 0; i < int(actors.size()); ++i) {
        auto& c = actors[i];
        auto& o = c.Object;
        o.Live = o.Visible = 1;
        o.Alpha = 1.f;
        o.Type = 390;
        const int t = tick + 337 * i;
        const int a = actions[(t/41) % std::size(actions)];
        assert(model.HasAction(a));
        o.PriorAction = o.CurrentAction;
        o.PriorAnimationFrame = o.AnimationFrame;
        o.CurrentAction = a;
        const int length = model.Actions[a].FrameCount;
        o.AnimationFrame = float((t%41) * length) / 41.f;
        o.Angle[2] = (13 * t) % 360;
        o.HeadAngle[0] = float(t % 47 - 23);
        o.HeadAngle[1] = float(t % 71 - 35);
        o.Scale = .75f + .03f * (i % 13);
        o.Position[0] = 19810.f + (i%20)*100;
        o.Position[1] = 5730.f + (i/20)*100;
        c.Class = GuestRole::ClassByte(GuestRole::Paladin);
        c.Appearance = i%5 == 0 ? GuestRole::Paladin : 0;
        c.Helper.Type = (t/135)%3 ? -1 : 818;
        casts[i] = {1+(t/41)%3, float(t%41)/40.f};
    }
}

static void frame(BMD& model, int tick, bool trace) {
    update(model, tick);
    ObjectPose_BeginBatch();
    // The first actor changes after the freeze to exercise the serial fallback.
    const int edited = tick % actors.size();
    actors[edited].Object.Angle[2] += .25f;
    constexpr auto floats = 200 * 12;
    static std::array<std::array<float, floats>, 400> poses{};
    const int sample = (edited + 23) % actors.size();
    float parent[12];
    char quaternions[sizeof(DAT_05826e18)];
    const auto bytes = model.NumBones * 12 * sizeof(float);
    for (int i = 0; i < int(actors.size()); ++i) {
        ObjectPose_PrepareBones(&actors[i].Object, &model, poses[i].data(), 1);
        if (trace) {
            writeData(poses[i].data(), bytes);
            writeData(DAT_05826e18, model.NumBones * 16);
            writeData(DAT_06989c9c_matrix, sizeof(parent));
        }
        if (i == sample) {
            std::memcpy(parent, DAT_06989c9c_matrix, sizeof(parent));
            std::memcpy(quaternions, DAT_05826e18, sizeof(quaternions));
        }
    }
    ObjectPose_EndBatch();
    // Compare one cached pose and one changed pose against the serial worker.
    for (int i : {sample, edited}) {
        std::array<float, floats> serial{};
        ObjectPose_PrepareBones(&actors[i].Object, &model, serial.data(), 1);
        assert(!std::memcmp(poses[i].data(), serial.data(), bytes));
        if (i == sample) {
            assert(!std::memcmp(parent, DAT_06989c9c_matrix, sizeof(parent)));
            assert(!std::memcmp(quaternions, DAT_05826e18, sizeof(quaternions)));
        }
    }
}

// This measures aggregate process CPU for the estimate, freeze, worker
// animation and join. Input preparation and serial consumption are excluded.
static void profilePreparation(BMD& model, int seed) {
    for (int live : {17, 18, 100, 400}) {
        const int repeats = live == 17 ? 512 : 32;
        std::clock_t ticks = 0;
        for (int i = -4; i < repeats; ++i) {
            update(model, 1000 + 53*seed + i);
            for (int j = live; j < 400; ++j) actors[j].Object.Live = 0;
            const auto start = std::clock();
            ObjectPose_BeginBatch();
            ObjectPose_EndBatch();
            const auto stop = std::clock();
            if (i >= 0) ticks += stop - start;
        }
        std::printf("%d,%.4f\n", live, 1e6*ticks/(repeats*double(CLOCKS_PER_SEC)));
    }
}

#ifndef __EMSCRIPTEN__
// Time only the main-thread reads after the workers have joined. The
// eligibility boundary and direct reuse decisions are checked in the
// guard translation unit. Retain a below-threshold serial control.
static void profileConsumption(BMD& model, int seed) {
    static std::array<std::array<float,200 * 12>,400> poses{};
    auto stamp=[] {
        timespec ts{};
        if (clock_gettime(CLOCK_THREAD_CPUTIME_ID,&ts)) std::abort();
        return static_cast<long long>(ts.tv_sec)*1000000000+ts.tv_nsec;
    };
    model.BodyHeight=0.f;
    constexpr int counts[]={17,18,100,400};
    for (int p=0;p<4;++p) {
        const int live=counts[(p+seed)%4];
        std::array<long long,13> samples;
        for (int k=-3;k<int(samples.size());++k) {
            update(model,1000+53*seed+k);
            for (int j=live;j<400;++j) actors[j].Object.Live=0;
            ObjectPose_BeginBatch();
            const auto start=stamp();
            for (int i=0;i<live;++i)
                ObjectPose_PrepareBones(&actors[i].Object,&model,poses[i].data(),1);
            const auto end=stamp();
            ObjectPose_EndBatch();
            if (k>=0) samples[k]=end-start;
        }
        std::sort(samples.begin(),samples.end());
        std::printf("%d,%.3f\n",live,samples[samples.size()/2]*.001);
    }
}
#endif

#ifdef POSE_BATCH_PAIR
#include "pose_batch_pair.h"
#endif

#ifdef __linux__
static long long processNs() {
    timespec ts{};
    if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts)) std::abort();
    return static_cast<long long>(ts.tv_sec) * 1000000000 + ts.tv_nsec;
}
#endif

#ifdef POSE_BATCH_ISOLATED
// Match the frame-pair inputs, but only one implementation is present.
// Sleep and check a rotating sample against the serial path outside timing.
static void profileIsolated(BMD& model, int seed) {
    static std::array<std::array<float, 200 * 12>, 400> poses{};
    model.BodyHeight = 0.f;
    const auto saved = model;
    for (int p = 0; p < 2; ++p) {
        const int live = (seed + p) % 2 ? 400 : 100;
        for (int k = -4; k < 16; ++k) {
            model = saved;
            update(model, 1000 + 53 * seed + k);
            for (int i = live; i < 400; ++i) actors[i].Object.Live = 0;
            model = saved;
            const auto start = processNs();
            ObjectPose_BeginBatch();
            const auto ready = processNs();
            for (int i = 0; i < live; ++i)
                ObjectPose_PrepareBones(&actors[i].Object, &model, poses[i].data(), 1);
            const auto done = processNs();
            ObjectPose_EndBatch();
            const auto total = processNs() - start;
            const int index = (seed * 11 + k + 4) % live;
            model = saved;
            std::array<float, 200 * 12> serial{};
            ObjectPose_PrepareBones(&actors[index].Object, &model, serial.data(), 1);
            assert(!std::memcmp(poses[index].data(), serial.data(), model.NumBones * 48));
            if (k >= 0)
                std::printf("%d,%d,%lld,%lld,%lld\n", live, k, ready - start, done - ready, total);
            std::this_thread::sleep_for(std::chrono::milliseconds(40));
        }
    }
    model = saved;
}
#endif

#ifdef POSE_GEAR
#include "pose_gear.h"
#endif
#ifdef POSE_DISPATCH
#include "pose_dispatch.h"
#endif

int main(int argc, char** argv) {
    assert(argc == 4 || argc == 5 || argc == 6);
    const int seconds = std::atoi(argv[1]), hz = std::atoi(argv[2]);
    assert(seconds >= 0 && seconds <= 7200 && hz >= 1 && hz <= 60);
    CharactersClient = reinterpret_cast<std::uintptr_t>(actors.data());
    Hero = reinterpret_cast<char*>(actors.data());
    Models = reinterpret_cast<std::uintptr_t>(ResourceTables::ModelBase());
    auto& model = AsModel(Models)[390];
    BMD__Open(&model, "", argv[3], 0);
    assert(model.NumBones > 0 && model.NumBones <= 200 && model.HasAction(131));
    model.BoneHead = ModelAnimationKeys::PlayerHead;
    auto& team = TransformWorkers::SharedTeam();
    std::fprintf(stderr, "%u workers, %d bones, %d actions, %d Hz\n", team.Workers(), model.NumBones, model.NumActions, hz);
    if (!team.Workers()) return 2;
    const bool checkWrap = argc == 5 && !std::strcmp(argv[4], "--check-wrap");
    const bool record = argc == 6 && !std::strcmp(argv[4], "--timeline");
    if (record && !seconds) return 2;
#ifndef __linux__
    if (record) return 2;
#endif
    if (argc >= 5 && !checkWrap && !record) {
        const int seed = std::atoi(argv[4]);
        assert(!seconds && seed >= 0 && seed < 1000);
        if (argc==5) profilePreparation(model, seed);
#ifndef __EMSCRIPTEN__
        else if (!std::strcmp(argv[5],"--consume")) profileConsumption(model,seed);
#endif
#ifdef POSE_BATCH_PAIR
        else if (!std::strcmp(argv[5],"--frame-pairs")) profileFramePairs(model,seed);
#endif
#ifdef POSE_BATCH_ISOLATED
        else if (!std::strcmp(argv[5], "--isolated")) profileIsolated(model, seed);
#endif
#ifdef POSE_DISPATCH
        else if (!std::strcmp(argv[5], "--dispatch")) profileDispatch(model,seed,POSE_DISPATCH);
#endif
#ifdef POSE_GEAR
        else if (!std::strcmp(argv[5],"--gear")) profileGear(model,seed,POSE_GEAR);
#endif
        else return 2;
    } else if (!seconds) {
        for (int k = 0; k < 32; ++k) frame(model, k, true);
#if !defined(POSE_BATCH_PAIR) && !defined(POSE_BATCH_ISOLATED) && !defined(POSE_DISPATCH) && !defined(POSE_GEAR)
        CheckPoseBatchGuards(actors.data(), model, checkWrap);
#endif
    } else {
        using namespace std::chrono;
#ifdef __linux__
        std::FILE* timeline = nullptr;
        if (record) {
            timeline = std::fopen(argv[5], "wx");
            if (!timeline) { std::perror(argv[5]); return 2; }
            if (std::fputs("tick,wall_ns,cpu_ns,start_delay_ns,minflt,majflt,nvcsw,nivcsw\n", timeline) < 0)
                return 2;
        }
#endif
        std::vector<double> times;
        times.reserve(60 * hz);
        int slow = 0;
        std::puts("tick,elapsed_s,poses,serial_checks,rss_kib,p50_us,p95_us,p99_us,max_us,over_50ms");
        const auto start = steady_clock::now();
        for (int k = 1; k <= seconds * hz; ++k) {
#ifdef __linux__
            rusage prior{};
            if (record && getrusage(RUSAGE_SELF, &prior)) return 2;
            const auto cpuStart = record ? processNs() : 0;
#endif
            const auto t = steady_clock::now();
            frame(model, k-1, false);
            const auto elapsed = steady_clock::now() - t;
            const auto us = duration<double, std::micro>(elapsed).count();
#ifdef __linux__
            if (record) {
                const auto cpu = processNs() - cpuStart;
                rusage after{};
                if (getrusage(RUSAGE_SELF, &after)) return 2;
                const auto due = start + microseconds(1000000LL * (k-1) / hz);
                const long long delay = duration_cast<nanoseconds>(t - due).count();
                const long long wall = duration_cast<nanoseconds>(elapsed).count();
                if (std::fprintf(timeline, "%d,%lld,%lld,%lld,%ld,%ld,%ld,%ld\n", k, wall, cpu, delay,
                                 after.ru_minflt - prior.ru_minflt, after.ru_majflt - prior.ru_majflt,
                                 after.ru_nvcsw - prior.ru_nvcsw, after.ru_nivcsw - prior.ru_nivcsw) < 0)
                    return 2;
            }
#endif
            times.push_back(us);
            slow += us > 50000;
            std::this_thread::sleep_until(start + microseconds(1000000LL * k / hz));
            if (k % (60 * hz) == 0 || k == seconds * hz) {
#ifdef __linux__
                if (record && std::fflush(timeline)) return 2;
#endif
                std::sort(times.begin(), times.end());
                auto q = [&](int pct) { return times[((times.size()*pct + 99)/100)-1]; };
                std::printf("%d,%.3f,%lld,%d,%ld,%.1f,%.1f,%.1f,%.1f,%d\n", k,
                    duration<double>(steady_clock::now()-start).count(), 400LL*k, 2*k, residentKiB(),
                    q(50), q(95), q(99), times.back(), slow);
                std::fflush(stdout);
                times.clear();
                slow = 0;
            }
        }
#ifdef __linux__
        if (record && std::fclose(timeline)) return 2;
#endif
    }
    BMD__Release(&model);
}
