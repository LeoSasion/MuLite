// Generate inputs once with shipped player animation data. The inputs
// correspond to the joints used by TickPaladinCape, before cloth integration.
#include "stdafx.h"
#include "functions.h"
#include "globals.h"
#include "game/entity/ObjectPose.h"
#include "game/entity/PaladinCast.h"
#include "game/entity/PaladinDrape.h"
#include "render/ResourceTables.h"
#include "model_fixture.h"
#include <cassert>
#include <cmath>
#include <cstdlib>

int SceneFlag=5;
static CHARACTER actor;
static PaladinCast::Pose cast;
namespace PaladinCast {
Pose Get(const CHARACTER* p) { assert(p==&actor); return cast; }
}

using namespace PaladinCape;
static Frame fromPose(BMD& model) {
    float bones[200][3][4]{};
    auto& o=actor.Object;
    model.BodyHeight=0;
    ObjectPose_PrepareBones(&o,&model,&bones[0][0][0],1);
    const auto joint=[&](int j) {
        const auto& b=bones[j];
        return load(o.Position)+Vec{b[0][3],b[1][3],b[2][3]}*o.Scale;
    };
    auto& b=bones[19];
    Vec yoke={b[0][2],b[1][2],b[2][2]}, normal={-b[0][1],-b[1][1],-b[2][1]};
    float yaw=o.Angle[2]*.01745329252f;
    return {joint(19)+normal*(17.f*o.Scale),yoke,{-std::sin(yaw),std::cos(yaw),0},
            joint(17),{joint(4),joint(11)},{joint(5),joint(12)},o.Position[2]+3*o.Scale,o.Scale};
}

int main(int argc,char** argv) {
    assert(argc==4);
    const int first=std::atoi(argv[2]), ticks=std::atoi(argv[3]);
    assert(first>=0 && first<10000 && ticks>0 && ticks<=10000);
    CharactersClient=reinterpret_cast<std::uintptr_t>(&actor);
    Hero=reinterpret_cast<char*>(&actor);
    Models=reinterpret_cast<std::uintptr_t>(ResourceTables::ModelBase());
    auto& model=AsModel(Models)[390];
    BMD__Open(&model,"",argv[1],0);
    assert(model.NumBones>19 && model.NumBones<=200 && model.HasAction(131));
    model.BoneHead=ModelAnimationKeys::PlayerHead;
    static_assert(sizeof(Frame)==26*sizeof(float));
    for (int n=0;n<5;++n) {
        auto& o=actor.Object;
        o.Live=o.Visible=1;
        o.Alpha=1;
        actor.Class=GuestRole::ClassByte(GuestRole::Paladin);
        actor.Appearance=GuestRole::Paladin;
        o.Type=390;
        o.CurrentAction=3;
        o.AnimationFrame=0;
        o.Scale=.75f+.05f*((first+n)%11);
        for (int k=0; k<ticks; ++k) {
            const int t=first*41+k;
            const int actions[]={3,15,23,35,40,44,61,62,67,66,63,47,78,79,81,85,129,131};
            int action=n==0 ? 3 : n==1 ? 15 : actions[(t/41)%18];
            assert(model.HasAction(action));
            o.PriorAction=o.CurrentAction;
            o.PriorAnimationFrame=o.AnimationFrame;
            o.CurrentAction=action;
            o.AnimationFrame=float((t%41)*model.Actions[action].FrameCount)/41.f;
            o.Angle[2]=float((n==0 ? first*15 : n==1 ? t : 13*t)%360);
            o.HeadAngle[0]=float(t%47-23);
            o.HeadAngle[1]=float(t%71-35);
            actor.Helper.Type=n==3 ? 818:-1;
            cast=n>=2 ? PaladinCast::Pose{1+(t/41)%3,float(t%41)/40.f} : PaladinCast::Pose{};
            const int u=n==0 ? 0:t;
            o.Position[0]=20100.f+900.f*std::sin(.012f*u)+(n==4 && k%79<24 ? 600.f:0.f);
            o.Position[1]=7500.f+500.f*std::cos(.013f*u);
            o.Position[2]=30.f;
            const auto f=fromPose(model);
            writeData(&f,sizeof(f));
        }
    }
    BMD__Release(&model);
}
