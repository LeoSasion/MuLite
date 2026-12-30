#pragma once
#if defined(MU_BENCHMARK)
#include "skill_local.h"

// Reproduce the two local, fixed-camera takes. Each take starts with a
// fresh scene. The only simulated input for aiming is the screen pixel.
namespace PaladinReview {
struct Trials {
    enum Take { Aim, Stops };
    explicit Trials(Take which): take(which) {}
    const Take take;
    LocalSkill cast;
    PaladinTravel::Target body{};
    float yaw=0;
    int tick=-6;
    int length() const { return take==Aim ? 416 : 339; }

    bool update(CHARACTER* h) {
        if (tick>=length() || !LocalSkill::equipped(h)) {
            PaladinSword::preview={};
            return false;
        }
        const int t=tick++;
        auto& o=h->Object;
        SetPlayerStop(h);
        PaladinSword::preview={PaladinSword::Idle};
        if (t<=14) o.Angle[2]=90.f;
        if (t<0) return true;
        return take==Aim ? aim(h,t) : stops(h,t);
    }

private:
    bool aim(CHARACTER* h,int t) {
        using namespace PaladinSword;
        auto& o=h->Object;
        auto turn=[&](int first,int count,float end) {
            if (t==first) yaw=o.Angle[2];
            if (t>=first && t<first+count)
                o.Angle[2]=yaw+(end-yaw)*ease((t-first+1.f)/count);
        };
        turn(79,16,110);
        turn(165,20,255);
        turn(318,14,270);
        if (t>=95 && t<=116) o.Angle[2]=110;
        if (t>=185 && t<=202) o.Angle[2]=255;
        if (t>=332 && t<=334) o.Angle[2]=270;
        // The jump supplies the initial height. The skill takes over at
        // its current phase and owns both vertical and horizontal movement.
        if ((t>=95 && t<116) || (t>=185 && t<202)) {
            const int j=t-(t<116 ? 95 : 185);
            const float phase=j<10 ? j*15.f/(9*28) : (15+13.f*(j-9)/6)/28;
            preview=j<=15 ? PaladinSword::Cue{Takeoff,phase} : PaladinSword::Cue{Air,.14f};
            const float u=(std::max)(0.f,(j-9)/22.f);
            o.Position[2]=RequestTerrainHeight(o.Position[0],o.Position[1])+o.Scale*Unit*7.2f*u*(1.f-u);
        }
        struct Input { int time,slot; float x,y; };
        constexpr Input inputs[]={{14,SkillL,21800,650},{116,SkillD,22047,875},
                                  {202,AirCombo,21897,965},{334,SkillL,21290,700}};
        for (const auto& e:inputs) {
            if (t!=e.time) continue;
            float point[]={e.x,e.y,RequestTerrainHeight(e.x,e.y)};
            int x=0,y=0;
            Camera_ProjectWorldToScreen(point,&x,&y);
            const auto oldX=MouseX,oldY=MouseY;
            MouseX=x;
            MouseY=y;
            const bool ok=cast.startFromCursor(h,e.slot);
            MouseX=oldX;
            MouseY=oldY;
            if (!ok) return false;
        }
        if (cast.body.active()) cast.tick(h,.04f);
        return true;
    }
    bool stops(CHARACTER* h,int t) {
        using namespace PaladinSword;
        auto& o=h->Object;
        if (t>=92 && t<107) o.Angle[2]=90+180*ease((t-91.f)/15);
        if (t>=107 && t<228) o.Angle[2]=270;
        if (t>=228 && t<241) o.Angle[2]=270-90*ease((t-227.f)/13);
        if (t>=241) o.Angle[2]=180;
        if (t==108) body={{o.Position[0]-3.50f*Unit*o.Scale,o.Position[1]},.90f*Unit*o.Scale};
        const auto* target=t>=108 && t<188 ? &body : nullptr;
        if ((t==14 || t==108 || t==195 || t==243) && !cast.start(h,SkillK,target)) return false;
        if (t==203) cast.interrupt();
        if (cast.body.active()) cast.tick(h,.04f,target);
        else preview={Idle};
        return true;
    }
};
}
#endif
