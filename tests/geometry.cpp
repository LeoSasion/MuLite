#include "stdafx.h"
#include "functions.h"
#include "globals.h"
#include "game/physics/ClothTypes.h"
#include "render/model/Skinning.h"
#include "platform/IFileSystem.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>
#include "model_fixture.h"

int SceneFlag = 5;
static int draws, positions, normals;
static float bones[512*12];
static float minimum[3] = {-25, -45, -78}, maximum[3] = {21, 66, 154}, bounds[12];

static void transform(BMD& m, int flags) {
    DAT_005597c4 = (flags & 1);
    m.LightEnable = (flags >> 1) & 1;
    EditFlag = flags & 4 ? 2 : 0;
    _DAT_005597c8 = flags & 8 ? 1.4f : 1.f;
    Skeleton_Transform(&m, bones, minimum, maximum, bounds, (flags >> 4) & 1);
}

// Compare the same attachment at each bone in local and translated modes.
static void sockets(BMD& m, int flags, float* out) {
    float offset[3] = {-4.f, 11.f, 0.f};
    for (int i = 0; i < m.NumBones; ++i) {
        float matrix[3][4];
        std::memcpy(matrix, bones + 12*i, sizeof matrix);
        BMD__TransformPosition(&m, matrix, offset, out + 3*i, (flags & 16) != 0);
    }
}

static void record(BMD& m, int flags, bool checkReserved) {
    ++draws;
    assert(m.NumBones >= 0 && m.NumBones <= 512);
    // Only guard the candidate. The pinned client writes to this reserved tail.
    const unsigned char guard = 0xa5 ^ flags;
    if (checkReserved) std::memset(m._unkB4, guard, sizeof m._unkB4);
    float before[512*3], after[512*3];
    sockets(m, flags, before);
    transform(m, flags);
    if (checkReserved) for (auto b : m._unkB4) assert(b == guard);
    sockets(m, flags, after);
    assert(!memcmp(before, after, m.NumBones * 3 * sizeof(float)));
    writeData(bounds, sizeof(bounds));
    if (m.NumBones) {
        const auto& palette = Skinning::Pose::Palette();
        assert(palette.size() == std::size_t(m.NumBones) * 12);
        assert(!memcmp(palette.data(), bones, palette.size() * sizeof(float)));
        writeData(Skinning::Pose::Direction(), 12);
        writeData(Skinning::Pose::Origin(), 12);
    }
    const auto* meshes = reinterpret_cast<const ClothModelMesh*>(m.Meshs);
    for (int i = 0; i < m.NumMeshs; ++i) {
        const auto& mesh = meshes[i];
        const float* verts = reinterpret_cast<const float*>(g_BoneVertexBuf + i * MeshBudget::VectorBytes);
        const float* norms = reinterpret_cast<const float*>(g_BoneChromeNormalBuf + i * MeshBudget::VectorBytes);
        const float* light = reinterpret_cast<const float*>(g_BoneNormalBuf) + i * MeshBudget::Elements;
        positions += mesh.VertexCount;
        normals += mesh.NormalCount;
        if (m.NumBones && mesh.VertexCount) {
            const auto* pose = Skinning::Pose::Find(&m, &mesh, verts, mesh.VertexCount);
            assert(pose && pose->normalCount == mesh.NormalCount);
            assert(!mesh.NormalCount || !memcmp(pose->lighting.data(), light, mesh.NormalCount * sizeof(float)));
        }
        for (int k = 0; k < mesh.VertexCount * 3; ++k) assert(std::isfinite(verts[k]));
        for (int k = 0; k < mesh.NormalCount * 3; ++k) assert(std::isfinite(norms[k]));
        writeData(verts, mesh.VertexCount * 12);
        writeData(norms, mesh.NormalCount * 12);
        writeData(light, mesh.NormalCount * 4);
    }
}

static void benchmark(std::vector<BMD>& models) {
    constexpr const char* names[] = {"direct", "lighting", "world", "scaled", "editor"};
    constexpr int modes[] = {0, 3, 19, 27, 23};
    for (int test = 0; test < 5; ++test) {
        auto run = [&]() {
            for (auto& model : models) transform(model, modes[test]);
        };
        for (int i = 0; i < 8; ++i) run();
        std::array<double, 41> costs;
        for (double& c : costs) {
            auto start = std::clock();
            for (int i = 0; i < 3; ++i) run();
            c = 1e6 * (std::clock() - start) / CLOCKS_PER_SEC / 3;
        }
        std::sort(costs.begin(), costs.end());
        std::printf("%s %.3f\n", names[test], costs[20]);
    }
}

int main(int argc, char** argv) {
    const bool bench = argc > 1 && std::string(argv[1]) == "--bench";
    const bool checkReserved = argc > 1 && std::string(argv[1]) == "--check-reserved";
    const int first = (bench || checkReserved) ? 2 : 1;
    std::vector<BMD> models(argc-first);
    assert(models.size() == 318);
    for (int i = 0; i < 512; ++i) {
        float angle[3] = {float(i%22), float(i*7%90), float(i*57%360)};
        Matrix_BuildFromEuler(angle, bones + i*12);
        bones[i*12+3] = .75f * i;
        bones[i*12+7] = -.081f * i;
        bones[i*12+11] = 7.75f * i;
    }
    float initialBones[512*12];
    std::memcpy(initialBones, bones, sizeof bones);
    for (std::size_t i = 0; i < models.size(); ++i) {
        auto& m = models[i];
        BMD__Open(&m, "", argv[i+first], 0);
        assert(m.Meshs && m.Actions);
        m.BodyScale = .5f + .04f * (i%43);
        m.BodyOrigin[0] = 20515.75f;
        m.BodyOrigin[1] = 300.f;
        m.BodyOrigin[2] = 6.125f;
        m.ShadowAngle[0] = (i*17)%360;
        m.ShadowAngle[1] = (i*37)%360;
        m.ShadowAngle[2] = (i*49)%360;
        if (!bench) for (int flags = 0; flags < 32; ++flags) {
            record(m, flags, checkReserved);
            assert(!memcmp(initialBones, bones, sizeof bones));
        }
    }
    if (bench) benchmark(models);
    else std::fprintf(stderr, "%d poses, %d vertices, %d normals\n",draws,positions,normals);
    for (auto& m : models) BMD__Release(&m);
}
