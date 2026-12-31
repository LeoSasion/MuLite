// Real character, map, item and FX snapshots through owner interpolation.
// The trace omits pointers so different executable layouts compare exactly.
#include "stdafx.h"
#include "game/frame/RenderInterpolation.h"
#include "game/frame/RenderSnapshots.h"
#include "game/frame/RenderDerivedState.h"
#include "game/frame/RenderFxSnapshots.h"
#include "game/terrain/Tower.h"
#include "scenes/ObjectRegistry.h"
#include "render/world/WorldSprites.cpp"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <ctime>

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
OBJECT prop{};
OBJECT* item=AsObject(Items+999*GROUND_ITEM_STRIDE+72);
const void* owners[]={people,people+399,CharacterView,item,&prop,Particles,Joints,Effects,
                      Boids,Butterfles,Planes,g_RenderPool_07c608a8,nullptr,Particles+1,
                      (const char*)people+1,Items+1};
float white[]={1,1,1};

void Step(int t) {
    RenderSnapshots_BeginStep();
    auto& actor=people[399];
    if (t%11==4) RenderSnapshots_NewCharacter(&actor);
    if (t%17==7) RenderSnapshots_NewItem(999);
    if (t%13==5) RenderFxSnapshots_New(Joints);
    if (t%7==1) RenderFxSnapshots_New(Particles);
    if (t%23==3) {
        SceneObjects::Unregister(&prop);
        SceneObjects::Register(&prop);
    }
    actor.Object.Teleport=t%10 < 4 ? t%10 : 0;
    people[0].Object.Position[0]+=8;
    actor.Object.Position[0]+=5;
    actor.Key=t/12;
    AsObject(CharacterView)->Position[2]+=7;
    prop.Position[2]-=4;
    item->Position[1]+=3;
    Effects[0].Position[1]+=(t%8==1 ? 400 : t%8==2 ? 401 : 10);
    Joints[0].Position[0]-=6;
    Particles[0].Position[1]+=9;
    Boids[0].Position[2]+=1;
    Butterfles[0].Position[1]-=2;
    Planes[0].Position[2]-=3;
    RenderSnapshots_EndStep();
    if (t%9==4) RenderFxSnapshots_New(Effects);
    if (t%19==3) RenderSnapshots_NewCharacter(people+399);
    if (t%14==5) RenderFxSnapshots_Reset();
}

void Setup() {
    Tower::ready=true;
    EnableMainRender=1;
    CharactersClient=reinterpret_cast<std::uintptr_t>(people);
    people[0].Object.Live=people[399].Object.Live=AsObject(CharacterView)->Live=1;
    item->Live=prop.Live=1;
    Effects[0].Live=Joints[0].Live=Particles[0].Live=1;
    Boids[0].Live=Butterfles[0].Live=Planes[0].Live=1;
    g_RenderPool_07c608a8[0]=1;
    SceneObjects::Register(&prop);
    Step(0);
}

template<class T> void Write(const T& x) {
    if (std::fwrite(&x,1,sizeof(x),stdout)!=sizeof(x)) std::abort();
}

void Capture(int group,int n) {
    ClearWorldSprites();
    for (int i=0;i<n;++i) {
        const auto* owner=owners[(i/group)%std::size(owners)];
        float p[]={float(i),float(-i),3.f};
        CreateSprite(100+i%8,p,1,white,reinterpret_cast<intptr_t>(owner),0,i%3);
    }
    Sprite_CaptureStep();
}

void Verify() {
    for (int t=1;t<=164;++t) {
        Step(t);
        const int remainder=t%41;
        Capture(1+t%19,t==164 ? kSpritePoolSize : 240);
        RenderDerivedState_Begin();
        RenderInterpolation_Begin(remainder);
        for (const void* owner:owners) {
            float offset[3]={1,2,3};
            const bool live=RenderInterpolation_OwnerOffset(owner,offset);
            assert(live==RenderInterpolation_OwnerContinuous(owner));
            if (owner==people) {
                assert(live);
                const float alpha=RenderSnapshots_Alpha(remainder);
                const float start=t*8.f;
                assert(offset[0]==(start+8.f*alpha)-(start+8.f));
                assert(offset[1]==0 && offset[2]==0);
            }
            if (!live) assert(offset[0]==1 && offset[1]==2 && offset[2]==3);
            Write(live); Write(offset);
        }
        Sprite_ReplayStep();
        assert(count==capturedCount);
        for (int i=0;i<count;++i) {
            assert(sprites[i].owner==captured[i].owner && sprites[i].texture==captured[i].texture);
            Write(sprites[i].position);
        }
        RenderInterpolation_End();
        RenderDerivedState_End();
        float inactive[3]{};
        for (const void* owner:owners) assert(!RenderInterpolation_OwnerOffset(owner,inactive));
    }
}

void Benchmark() {
    Step(1); Step(2);
    RenderDerivedState_Begin();
    RenderInterpolation_Begin(20);
    for (int group:{1,4,32}) {
        Capture(group,kSpritePoolSize);
        constexpr int repeats=100;
        const auto start=std::clock();
        for (int i=0;i<repeats;++i) {
            count=0;
            Sprite_ReplayStep();
        }
        std::printf("owners-%d %.3f\n",group,1e6*(std::clock()-start)/CLOCKS_PER_SEC/repeats);
    }
    RenderInterpolation_End();
    RenderDerivedState_End();
}
}

int main(int argc,char**) {
    Setup();
    if (argc>1) Benchmark(); else Verify();
    SceneObjects::Unregister(&prop);
}
