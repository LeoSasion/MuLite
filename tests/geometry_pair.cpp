#include "stdafx.h"
#include "functions.h"
#include "globals.h"
#include "game/physics/ClothTypes.h"
#include "render/model/Skinning.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <random>
#include <thread>
#include <vector>
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif
#include "model_fixture.h"

int SceneFlag=5;
decltype(Skeleton_Transform) ReferenceSkeleton_Transform, ControlSkeleton_Transform;

namespace {
float bones[512*12], minimum[3]={-25,-45,-78}, maximum[3]={21,66,154}, bounds[12];
using Transform=decltype(&Skeleton_Transform);

long long stamp()
{
#ifdef __EMSCRIPTEN__
    return static_cast<long long>(emscripten_get_now()*1e6);
#else
    timespec t{};
    assert(!clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&t));
    return t.tv_sec*1000000000LL+t.tv_nsec;
#endif
}

void run(Transform transform, BMD& m, int flags)
{
    DAT_005597c4=flags&1;
    m.LightEnable=(flags>>1)&1;
    EditFlag=flags&4 ? 2:0;
    _DAT_005597c8=flags&8 ? 1.4f:1.f;
    transform(&m,bones,minimum,maximum,bounds,(flags>>4)&1);
}

// Initialize the unlit buffer as well. Its previous contents are observable
// to later consumers even when the transform doesn't request lighting.
template<typename F> void buffers(BMD& m, F visit)
{
    visit(bounds,sizeof(bounds));
    const auto* meshes=reinterpret_cast<const ClothModelMesh*>(m.Meshs);
    for (int i=0; i<m.NumMeshs; ++i) {
        const auto& mesh=meshes[i];
        const auto offset=i*MeshBudget::VectorBytes;
        visit(g_BoneVertexBuf+offset,mesh.VertexCount*12);
        visit(g_BoneChromeNormalBuf+offset,mesh.NormalCount*12);
        visit(reinterpret_cast<float*>(g_BoneNormalBuf)+i*MeshBudget::Elements,mesh.NormalCount*4);
    }
}

void compare(BMD& m, int flags, const std::array<Transform,3>& functions)
{
    std::vector<unsigned char> expected;
    for (auto fn:functions) {
        buffers(m,[](void* ptr,std::size_t size){ std::memset(ptr,0xa5,size); });
        run(fn,m,flags);
        std::size_t offset=0;
        buffers(m,[&](const void* ptr,std::size_t size){
            if (!size) return;
            if (fn==functions.front()) {
                auto* first=static_cast<const unsigned char*>(ptr);
                expected.insert(expected.end(),first,first+size);
            } else {
                assert(offset+size<=expected.size());
                assert(!std::memcmp(expected.data()+offset,ptr,size));
            }
            offset+=size;
        });
        assert(offset==expected.size());
    }
}
}

int main(int argc, char** argv)
{
    assert(argc==322);
    const int seed=std::atoi(argv[1]), frames=std::atoi(argv[2]), gap=std::atoi(argv[3]);
    assert(seed>0 && frames>0 && gap>=0);
    std::mt19937 random(seed);
    std::vector<BMD> models(318);
    for (int i=0; i<512; ++i) {
        float angle[3]={float(random()%360),float(random()%360),float(random()%360)};
        Matrix_BuildFromEuler(angle,bones+i*12);
        bones[i*12+3]=.75f*i;
        bones[i*12+7]=-.081f*i;
        bones[i*12+11]=7.75f*i;
    }
    for (int i=0; i<318; ++i) {
        auto& m=models[i];
        BMD__Open(&m,"",argv[i+4],0);
        assert(m.Meshs && m.Actions && m.NumBones>=0 && m.NumBones<=512);
        m.BodyScale=.5f+.04f*(i%43);
        m.BodyOrigin[0]=20515.75f;
        m.BodyOrigin[1]=300.f;
        m.BodyOrigin[2]=6.125f;
        for (auto& axis:m.ShadowAngle) axis=float(random()%360);
    }
    const std::array<Transform,3> functions={ReferenceSkeleton_Transform,Skeleton_Transform,ControlSkeleton_Transform};
    std::array<int,5> modes={0,3,19,27,23};
    std::shuffle(modes.begin(),modes.end(),random);
    for (int flags:modes) {
        for (auto& m:models) compare(m,flags,functions);
        for (int i=0; i<frames; ++i) {
            std::array<int,3> order={0,1,2};
            std::shuffle(order.begin(),order.end(),random);
            long long times[3]{};
            for (int k:order) {
                const auto start=stamp();
                for (auto& m:models) run(functions[k],m,flags);
                times[k]=stamp()-start;
            }
            std::printf("%d,%d,%d,%d,%lld,%lld,%lld\n",seed,flags,i,100*order[0]+10*order[1]+order[2],
                        times[0],times[1],times[2]);
            if (gap) std::this_thread::sleep_for(std::chrono::milliseconds(gap));
        }
    }
    for (auto& m:models) BMD__Release(&m);
}
