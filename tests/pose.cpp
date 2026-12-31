// Replay the installed MLB1 pose inputs without an OpenGL or WebGPU context.
#include "stdafx.h"
#include "functions.h"
#include "globals.h"
#include "game/entity/ObjectPose.h"
#include "game/entity/PaladinCast.h"
#include "model_fixture.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <string>

namespace PaladinCast {
Pose cast;
Pose Get(const CHARACTER*) { return cast; }
}

static CHARACTER character{};
static std::array<float, 512*12> matrices;
static int poses, bones, actions;

static void trace(BMD& m) {
    ++poses;
    bones += m.NumBones;
    for (int i = 0; i < 12 * m.NumBones; ++i) assert(std::isfinite(matrices[i]));
    writeData(matrices.data(), (m.NumBones * 12 + 1) * sizeof(float));
    writeData(DAT_05826e18, std::min(200, int(m.NumBones) + 1) * 16);
    writeData(DAT_06989c9c_matrix, sizeof(DAT_06989c9c_matrix));
    writeData(&m.BodyScale, sizeof(m.BodyScale));
    writeData(m.BodyAngle, sizeof(m.BodyAngle));
    writeData(m.BodyOrigin, sizeof(m.BodyOrigin));
    writeData(&m.CurrentAction, sizeof(m.CurrentAction));
    writeData(&m.CurrentAnimation, sizeof(m.CurrentAnimation));
    writeData(&m.CurrentAnimationFrame, sizeof(m.CurrentAnimationFrame));
}

static void pose(BMD& m, int a, int b, float f, float prev, int mode, int k) {
    auto& o = character.Object;
    o.CurrentAction = a;
    o.PriorAction = b;
    o.AnimationFrame = f;
    o.PriorAnimationFrame = prev;
    o.Angle[0] = (k % 71) - 35;
    o.Angle[1] = (k % 15) - 8;
    o.Angle[2] = (k * 39) % 360;
    o.HeadAngle[0] = k % 2 ? (k % 49) - 24 : 0;
    o.HeadAngle[1] = k % 2 ? (k % 53) - 26 : 0;
    o.Scale = .65f + .01f * (k % 80);
    o.Position[0] = 19741.5f;
    o.Position[1] = 7744;
    o.Position[2] = 42;
    m.BodyHeight = k % 32;
    if (mode & 4) {
        m.CurrentAction = a;
        unsigned raw;
        memcpy(&raw, &prev, sizeof(raw));
        BMD_Animation(&m, matrices.data(), f, raw, b, reinterpret_cast<unsigned*>(o.Angle),
                      o.HeadAngle, 1, k & 1);
    } else {
        character.Appearance = mode ? GuestRole::Paladin : 0;
        character.Helper.Type = mode == 2 ? 819 : -1;
        PaladinCast::cast = {mode ? k % 4 : 0, (k % 101) * .01f};
        ObjectPose_PrepareBones(&o, &m, matrices.data(), k & 1);
    }
}

static void replay(BMD& m, bool player) {
    assert(m.NumBones >= 0 && m.NumBones < 512);
    matrices.fill(-3.25f);
    std::fill_n(DAT_06989c9c_matrix, 12, .75f);
    std::memset(DAT_05826e18, 0x33, sizeof(DAT_05826e18));
    character.Object.Type = player ? 390 : 0;
    actions += m.NumActions;
    for (int a = 0; a < m.NumActions; ++a) {
        const int count = m.Actions[a].FrameCount;
        for (int i = 0; i < count; ++i) {
            int b = (a + 1) % m.NumActions;
            pose(m, a, a, i, i, 0, i);
            trace(m);
            pose(m, a, a, i + .42f, i == 0 ? count - 1 : i - 1, 0, i + 1);
            trace(m);
            pose(m, a, b, i + .999f, 0, 4, i + 2);
            trace(m);
            if (player) {
                for (int mode : {1, 2}) {
                    pose(m, a, b, i + .5f, m.Actions[b].FrameCount - 1, mode, i * 9 + a);
                    trace(m);
                }
            }
        }
    }
    pose(m, 255, 255, -.5f, -1.f, 0, 1);
    trace(m);
    pose(m, 0, 0, 32766.75f, 32766.f, 0, 2);
    trace(m);
}

static void benchmark(BMD& m) {
    assert(m.NumActions > 90);
    character.Object.Type = 390;
    constexpr const char* labels[] = {"idle","running","combat","paladin","mounted"};
    constexpr int count = 256;
    for (int scenario = 0; scenario < 5; ++scenario) {
        const int mode = scenario > 2 ? scenario - 2 : 0;
        auto series = [&](int n) {
            for (int k = 0; k < n; ++k) {
                const int a = scenario == 0 ? 3 : scenario == 1 ? 23 : (k % 58) + 34;
                const int frames = m.Actions[a].FrameCount;
                const int i = k % frames;
                const int b = (scenario > 1 && k % 7 == 0) ? 3 : a;
                pose(m, a, b, i + .02f * (k % 50), i == 0 ? frames - 1 : i - 1, mode, k);
            }
        };
        series(1024);
        std::array<double, 41> samples;
        for (double& sample : samples) {
            const auto start = std::clock();
            series(count);
            sample = 1e9 * (std::clock() - start) / CLOCKS_PER_SEC / count;
        }
        std::sort(samples.begin(), samples.end());
        std::printf("%s %.3f\n", labels[scenario], samples[samples.size() / 2]);
    }
}

// Direct callers include equipment, whose transforms need not be orthogonal.
static void equipment() {
    uint32_t seed = 4450;
    auto next = [&]() {
        seed = seed * 1664525u + 1013904223u;
        return float(int(seed >> 8) - 0x800000) * .000001f;
    };
    float parent[12], child[12], result[12];
    for (int i = 0; i < 4096; ++i) {
        for (float& x : parent) x = i % 7 ? next() : -0.f;
        for (float& x : child) x = i % 5 ? next() : 0.f;
        R_ConcatTransforms(parent, child, result);
        writeData(result, sizeof(result));
    }
}

int main(int argc, char** argv) {
    CharactersClient = reinterpret_cast<std::uintptr_t>(&character);
    character.Class = GuestRole::ClassByte(GuestRole::Paladin);
    bool bench = argc >= 2 && std::string(argv[1]) == "--bench";
    if (!bench) equipment();
    int players = 0;
    for (int i = 1 + bench; i < argc; ++i) {
        BMD model{};
        BMD__Open(&model, "", argv[i], 0);
        assert(model.Meshs && model.Actions);
        bool player = std::string(argv[i]) == "Content/player/base/player.bmd";
        if (player) {
            ++players;
            model.BoneHead = ModelAnimationKeys::PlayerHead;
            if (bench) benchmark(model);
        }
        if (!bench) replay(model, player);
        BMD__Release(&model);
    }
    assert(players == 1);
    if (!bench) std::fprintf(stderr, "%d models, %d actions, %d poses and %d bone slots\n", argc - 1, actions, poses, bones);
}
