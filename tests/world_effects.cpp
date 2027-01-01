// Use the installed MLT1 population, WorldEffects, material RNG, model context
// and Lost Tower sprite generator. Replace animation, lighting, owner
// continuity and the final sprite sink with deterministic inputs and a trace.
#include "stdafx.h"
#include "game/terrain/TowerFloor.h"
#include "game/frame/RenderInterpolation.h"
#include "game/entity/ObjectPose.h"
#include "render/world/WorldEffects.h"
#include "scenes/ObjectRegistry.h"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <new>

int SceneFlag=5;
DWORD EditFlag=0;
float WorldTime=0.f;
alignas(16) char g_BoneScratch[200*0x30];
static BMD models[160]{};
std::uintptr_t Models=reinterpret_cast<std::uintptr_t>(models);

namespace {
OBJECT props[1024]{};
size_t count=0, allocations=0, bytes=0;
int lights=0, poses=0, bounds=0, draws=0, checks=0;
float fraction=0;
bool continuous=true, capture=true;
template<class T> void emit(const T& value) {
    if (capture && std::fwrite(&value,sizeof(value),1,stdout)!=1) std::abort();
}
}
void* operator new(std::size_t size) {
    ++allocations;
    bytes+=size;
    if (auto* p=std::malloc(size?size:1)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p,std::size_t) noexcept { std::free(p); }
bool RenderInterpolation_OwnerContinuous(const void*) { ++checks; return continuous; }
float RenderInterpolation_Alpha() { return fraction; }
void Entity_GetLightScale(std::uintptr_t,std::uintptr_t) { ++lights; }
void ObjectPose_PrepareBounds(OBJECT*,char) { ++bounds; }
void ObjectPose_PrepareBones(OBJECT* o,void*,float* bones,char) {
    ++poses;
    for (int i:{1,15,19,21}) {
        for (int j=0;j<3;++j) bones[12*i+j]=o->Position[j]+i+j;
    }
}
void BMD_TransformPosition(void*,float* bone,float* offset,float* out,char) {
    for (int i=0;i<3;++i) out[i]=bone[i]+offset[i];
}
int CreateSprite(unsigned short type,float* position,float scale,float* light,
                 intptr_t owner,float angle,int mode) {
    ++draws;
    if (capture) {
        const int index=int(reinterpret_cast<const OBJECT*>(owner)-props);
        assert(index>=0 && size_t(index)<count);
        emit(index); emit(type); emit(scale); emit(angle); emit(mode);
        for (int i=0;i<3;++i) { emit(position[i]); emit(light[i]); }
    }
    return 0;
}
namespace {
void Load(const char* path) {
    TowerFloor::Data floor;
    auto* file=std::fopen(path,"rb");
    if (!file || !TowerFloor::Read(file,floor) || std::fclose(file)) std::abort();
    count=floor.objects.size();
    assert(count==921 && count<=std::size(props));
    for (size_t i=0;i<count;++i) {
        const auto& obj=floor.objects[i];
        auto& o=props[i];
        o.Live=1; o.Type=obj.type; o.Alpha=1;
        std::memcpy(o.Position,obj.position,sizeof(o.Position));
        assert(o.Type>=0 && o.Type<int(std::size(models)));
        SceneObjects::Register(&o);
    }
    for (auto& model:models) model.NumActions=1;
    Tower::ready=true;
}
void Tick(OBJECT& obj) { WorldEffects_Tick(reinterpret_cast<intptr_t>(&obj)); }
void Reset() { lights=poses=bounds=draws=checks=0; }
void Check() {
    WorldEffects_BeginStep();
    for (size_t i=0;i<count;++i) Tick(props[i]);
    for (size_t i=0;i<count;++i) WorldEffects_Draw(props+i);
    assert(draws==57 && bounds==921 && poses==921 && lights==921);
    // Full floor has 51 torches and one six-sprite lamp. Include both
    // lamp variants, crystals and empty frames in a separate moving scene.
    const short kinds[]={9,19,20,40,4,23,3,1};
    for (int t=0;t<54;++t) {
        Reset();
        WorldTime=t*97.25f;
        fraction=float(t%5)*.25f;
        continuous=t%8!=6;
        if (t==12 || t==18) ++SceneFlag;
        Tower::ready=t!=22;
        WorldEffects_BeginStep();
        for (int j=0;j<48;++j) {
            const int i=t%2 ? 47-j : j;
            auto& o=props[i];
            o.Type=kinds[(i+t/7)%8];
            o.Alpha=i%9==0?0.f:1.f;
            o.HiddenMesh=i%11==0?-2:0;
            o.Position[0]=float(3*t+i);
            o.Position[2]=float(t-2*i);
            o.Live=(t+i)%19!=0;
            if (t==9 || t==27 || (t+i)%13==3) continue;
            Tick(o); Tick(o);
        }
        if (t==2) SceneObjects::Unregister(&props[1]);
        if (t==3) SceneObjects::Register(&props[1]);
        if (t==5 || t==25) {
            SceneObjects::Unregister(&props[2]);
            SceneObjects::Register(&props[2]);
            Tick(props[2]); // already processed if it was visible before reuse
        }
        if (t==10) props[3].Type=9;
        if (t==19) props[4].Live=0;
        if (t==30) Tower::ready=false;
        for (int pass=0;pass<2;++pass) {
            for (int i=47;i>=0;--i) WorldEffects_Draw(&props[i]);
            emit(draws); emit(checks);
            fraction=1.f-fraction;
        }
        assert(lights==poses && poses==bounds);
        if (t==9 || t==27 || t==30) assert(!draws);
        emit(poses); emit(std::rand());
    }
}
void Bench() {
    capture=false;
    // Sparse, whole floor with one or three draws, alternating half floors.
    for (int mode:{0,1,2,3}) {
        // Flush any history before warming each input independently.
        for (int i=0;i<4;++i) WorldEffects_BeginStep();
        const int loops=mode==0?96:24;
        const size_t n=mode==0?64:count;
        const int passes=mode==1?1:3;
        auto include=[&](int t,size_t i) { return mode!=3 || i%2==size_t(t&1); };
        double tick=0, draw=0;
        size_t alloc=0, size=0;
        for (int i=-4;i<loops;++i) {
            Reset();
            allocations=bytes=0;
            const auto start=std::clock();
            WorldEffects_BeginStep();
            for (size_t k=0;k<n;++k) if (include(i,k)) Tick(props[k]);
            const auto middle=std::clock();
            for (int j=0;j<passes;++j)
                for (size_t k=0;k<n;++k) if (include(i,k)) WorldEffects_Draw(&props[k]);
            const auto end=std::clock();
            if (i>=0) {
                tick+=middle-start; draw+=end-middle;
                alloc+=allocations; size+=bytes;
            }
        }
        const double us=1.e6/CLOCKS_PER_SEC/loops;
        std::printf("%d,%zu,%d,%d,%zu,%zu,%.3f,%.3f\n",mode,n,passes,draws,alloc/loops,size/loops,tick*us,draw*us);
    }
}
}
int main(int argc,char** argv) {
    assert(argc==2 || argc==3);
    Load(argv[1]);
    std::srand(3501);
    if (argc==3) Bench();
    else Check();
}
