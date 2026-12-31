// Validate the resident draw guard shared by GL and WebGPU, without a GPU.
#include "stdafx.h"
#include "functions.h"
#include "globals.h"
#include "game/physics/ClothTypes.h"
#include "render/model/Skinning.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <ctime>
#include <limits>
#include <string>
#include <vector>
#include "model_fixture.h"

int SceneFlag = 5;
static float bones[512*12];
static int checks = 0;
static void verify(bool actual, bool expected) {
    assert(actual == expected);
    writeData(&actual, sizeof(actual));
    ++checks;
}

struct Draw {
    Skinning::Pose::Mesh mesh;
    std::array<float,3> body;
    std::vector<float> colors;
    void fill() {
        colors.resize(mesh.normalCount * 3);
        for (int i = 0; i < mesh.normalCount; ++i)
            for (int k = 0; k < 3; ++k) colors[i*3+k] = mesh.lighting[i] * body[k];
    }
    bool valid() const {
        return Skinning::Pose::LightMatches(mesh, colors.data(), mesh.normalCount, body.data());
    }
    void check() {
        verify(valid(), true);
        verify(Skinning::Pose::LightMatches(mesh, nullptr, mesh.normalCount, body.data()), false);
        verify(Skinning::Pose::LightMatches(mesh, colors.data(), mesh.normalCount + 1, body.data()), false);
        for (float& v : colors) {
            const float saved = v;
            v = std::nextafter(v, std::numeric_limits<float>::infinity());
            verify(valid(), false);
            v = saved;
        }
    }
};

static void edgeCases() {
    Draw d{};
    using Limits = std::numeric_limits<float>;
    d.body = {0.f, -0.f, .777f};
    verify(Skinning::Pose::LightMatches(d.mesh, d.body.data(), 0, nullptr), true);
    for (int count = 1; count <= 33; ++count) {
        d.mesh.normalCount = count;
        d.mesh.lighting.push_back(.03125f * count);
        d.fill();
        for (float& c : d.colors) if (c == 0) c = -c;
        d.check();
        for (float& c : d.colors) {
            float saved = c;
            c = Limits::quiet_NaN();
            verify(d.valid(), false);
            c = saved;
        }
        for (float& c : d.mesh.lighting) {
            float saved = c;
            c = Limits::quiet_NaN();
            verify(d.valid(), false);
            c = saved;
        }
    }
}

static void capture(std::vector<Draw>& draws, BMD& m, int seed, bool bench) {
    float lo[3] = {-25, -45, -78}, hi[3] = {21, 66, 154}, bounds[12];
    DAT_005597c4 = 1;
    m.LightEnable = 1;
    EditFlag = 2;
    _DAT_005597c8 = 1.f;
    m.BodyScale = 1.f;
    m.ShadowAngle[0] = (seed*17)%360;
    m.ShadowAngle[1] = (seed*37)%360;
    m.ShadowAngle[2] = (seed*49)%360;
    Skeleton_Transform(&m, bones, lo, hi, bounds, 1);
    const auto* meshes = reinterpret_cast<const ClothModelMesh*>(m.Meshs);
    for (int i = 0; i < m.NumMeshs; ++i) {
        const auto& mesh = meshes[i];
        if (!m.NumBones || !mesh.VertexCount || !mesh.NormalCount) continue;
        const float* verts = reinterpret_cast<const float*>(g_BoneVertexBuf + i * MeshBudget::VectorBytes);
        const auto* pose = Skinning::Pose::Find(&m, &mesh, verts, mesh.VertexCount);
        assert(pose && pose->normalCount == mesh.NormalCount);
        if (!bench) {
            auto changed = pose->world;
            changed.back() = std::nextafter(changed.back(), std::numeric_limits<float>::infinity());
            verify(Skinning::Pose::Find(&m, &mesh, changed.data(), mesh.VertexCount) != nullptr, false);
            verify(Skinning::Pose::Find(&m, &mesh, verts, mesh.VertexCount - 1) != nullptr, false);
            writeData(&pose->normalCount, sizeof(pose->normalCount));
            writeData(pose->lighting.data(), pose->lighting.size()*sizeof(float));
        }
        Draw& d = draws.emplace_back();
        d.mesh = *pose;
        d.body = {.85f + (seed % 11) * .03f, .85f, 1.2f};
        d.fill();
        if (!bench) d.check();
    }
}

static void benchmark(std::vector<Draw>& draws) {
    constexpr const char* modes[]{"hit", "first", "last", "mixed"};
    for (int mode = 0; mode < 4; ++mode) {
        int expected = 0;
        for (std::size_t j = 0; j < draws.size(); ++j) {
            auto& d = draws[j];
            d.fill();
            if (mode == 1 || (mode == 3 && j % 10 == 0)) d.colors[0] += 1.f;
            else if (mode == 2 || (mode == 3 && j % 10 == 1)) d.colors.back() += 1.f;
            else ++expected;
        }
        auto run = [&] {
            int matches = 0;
            for (const auto& d : draws) matches += d.valid();
            assert(matches == expected);
        };
        const int repeat = mode == 1 ? 120 : 8;
        for (int i = 0; i < 8; ++i) run();
        std::array<double, 41> costs;
        for (double& c : costs) {
            const auto start = std::clock();
            for (int i = 0; i < repeat; ++i) run();
            c = 1e6 * (std::clock() - start) / CLOCKS_PER_SEC / repeat;
        }
        std::sort(costs.begin(), costs.end());
        std::printf("%s %.4f\n", modes[mode], costs[20]);
    }
}

int main(int argc, char** argv) {
    const bool bench = argc > 1 && std::string(argv[1]) == "--bench";
    assert(argc == 319 + bench);
    if (!bench) edgeCases();
    for (int i = 0; i < 512; ++i) {
        float angle[3] = {float(i%22), float(i*7%90), float(i*57%360)};
        Matrix_BuildFromEuler(angle, bones + i*12);
    }
    std::vector<Draw> draws;
    std::vector<BMD> models(318);
    for (int i = 0; i < 318; ++i) {
        auto& m = models[i];
        BMD__Open(&m, "", argv[i+1+bench], 0);
        assert(m.Meshs && m.Actions);
        capture(draws, m, i, bench);
    }
    assert(!draws.empty());
    if (bench) benchmark(draws);
    else {
        std::vector<int> lengths;
        int normals = 0;
        for (auto& d : draws) {
            lengths.push_back(d.mesh.normalCount);
            normals += d.mesh.normalCount;
        }
        std::sort(lengths.begin(), lengths.end());
        std::fprintf(stderr, "%d checks, %zu meshes, %d normals (min %d, median %d, max %d)\n",
                     checks, lengths.size(), normals, lengths.front(), lengths[lengths.size()/2], lengths.back());
    }
    for (auto& m : models) BMD__Release(&m);
}
