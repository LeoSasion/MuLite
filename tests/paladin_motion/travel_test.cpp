#include "game/entity/PaladinDisplace.h"
#include "review_travel.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>

using namespace PaladinSword;
using namespace PaladinTravel;

static void near(float a,float b) {
    assert(std::abs(a-b)<.0005f);
}

// Integrate the same cast at different frame rates. Test interrupted and
// repeated samples independently of the normal 25 Hz simulation clock.
static void check(int id,float forward,float left=0.f) {
    for (int hz:{13,25,60,120}) {
        Motion m;
        m.begin(id,20.f,1.8f);
        float f=0.f,l=0.f;
        for (int tick=0;tick<=int(duration(id)*hz)+1;++tick) {
            const float t=float(tick)/hz;
            const Offset step=m.advance(t);
            f+=step.forward;
            l+=step.left;
            const auto duplicate=m.advance(t);
            near(duplicate.forward,0);
            near(duplicate.left,0);
            near(duplicate.height,step.height);
            assert(step.height>=0 && step.height<=2.251f);
        }
        near(f,forward);
        near(l,left);
        near(m.last.height,0.f);
        near(m.advance(0).forward,0);
        near(m.advance(std::numeric_limits<float>::quiet_NaN()).forward,0);
    }
}

static void checkWorld() {
    const Point at{1050.f,1050.f};
    const float scale=.9f, unit=Unit*scale;
    const auto open=[](int,int){return false;};
    const auto wall=[](int x,int){return x==13;};
    const Target nearBody{{at.x+3.5f*unit,at.y},.9f*unit};
    const Point point{at.x+3*unit,at.y+2*unit};
    const Point distant{at.x+8*unit,at.y};
    const Point behind{at.x-2*unit,at.y};
    auto reached=[](Point a,Point b) { assert(std::hypot(a.x-b.x,a.y-b.y)<.01f); };
    for (int hz : {1,13,25,60,120}) {
        Skill s;
        const float dt=1.f/hz;
        auto finish=[&](auto solid,const Target* target=nullptr) {
            for (int k=0;k<6*hz && s.active();++k) s.advance(dt,solid,target);
            assert(!s.active());
            near(s.height,0.f);
        };
        assert(s.start(SkillK,at,90,scale,0,open));
        finish(open);
        reached(s.pos,{at.x+7*unit,at.y});
        assert(s.start(SkillK,at,90,scale,0,open,&nearBody));
        finish(open,&nearBody);
        reached(s.pos,{at.x+2.6f*unit,at.y});
        assert(s.start(SkillK,at,90,scale,0,wall));
        finish(wall);
        reached(s.pos,{1300.f-.18f*unit-.05f,at.y});
        assert(s.start(SkillL,at,90,scale,0,open,nullptr,&point));
        near(s.facing(),90);
        assert(!s.start(SkillL,at,90,scale,0,open,nullptr,&distant));
        finish(open);
        reached(s.pos,point);
        assert(s.start(SkillL,at,90,scale,0,open,nullptr,&distant));
        finish(open);
        reached(s.pos,{at.x+5*unit,at.y});
        assert(s.start(SkillL,at,90,scale,0,wall,nullptr,&distant));
        finish(wall);
        reached(s.pos,{1300.f-.18f*unit-.05f,at.y});
        for (auto id : {AirCombo,SkillD}) {
            const Point goal{at.x+unit,at.y+.4f*unit};
            assert(!s.start(id,at,90,scale,0,open,nullptr,&goal));
            assert(s.start(id,at,90,scale,1.7f*unit,open,nullptr,&goal));
            finish(open);
            reached(s.pos,goal);
        }
    }
    Skill s;
    assert(!s.start(Idle,at,90,scale,0,open));
    assert(!s.start(SkillK,at,90,scale,0,open,nullptr,&point));
    assert(!s.start(SkillL,at,90,scale,0,open,nullptr,&behind));
    assert(!s.start(SkillL,at,90,scale,0,open,nullptr,&at));
    const Point invalid{std::numeric_limits<float>::quiet_NaN(),0};
    assert(!s.start(SkillL,at,90,scale,0,open,nullptr,&invalid));
    const Point wide{at.x+unit,at.y+1.2f*unit};
    assert(s.start(SkillL,at,90,scale,0,open,nullptr,&wide));
    near(s.aim.turn,42);
    s.advance(.82f,open);
    const float h=s.height;
    const Point airStop=s.pos;
    assert(h>2*unit);
    s.cancel();
    near(s.height,h);
    s.advance(.04f,open);
    assert(s.falling && s.height<h && s.height>0);
    s.advance(.6f,open);
    reached(s.pos,airStop);
    assert(!s.active());
    near(s.height,0);
    assert(s.start(SkillK,at,90,scale,0,open));
    s.advance(.32f,open);
    const Point stop=s.pos;
    near((stop.x-at.x)/unit,2.29832f);
    s.cancel();
    s.advance(3.f,open);
    reached(s.pos,stop);
    assert(s.start(SkillK,at,90,scale,0,open));
    s.advance(.7f,wall);
    const Point blocked=s.pos;
    s.advance(.05f,open);
    reached(s.pos,blocked);
    s.advance(3.f,open);
    reached(s.pos,{blocked.x+1.5f*unit,at.y});
    // A diagonal path cannot cut through a blocked tile's corner.
    const auto corner=[](int x,int y){return x==13 && y==12;};
    assert(s.start(SkillL,at,90,scale,0,corner,nullptr,&point));
    s.advance(4,corner);
    assert(s.pos.x<1300-.18f*unit && s.pos.y>1180);
}

int main() {
    checkWorld();
    check(Cut1,.52f);
    check(Cut2,.56f);
    check(Combo,1.6f);
    check(AirCombo,2.f);
    check(SkillK,7.f);
    check(SkillL,5.f);
    check(SkillD,4.f);
    check(SkillH,2.6f);
    check(SkillB,1.f);
    check(SkillG,2.26f);
    check(GuardUp,-.20f);
    check(GuardDown,0);
    check(Parry,.45f);
    check(Hit,-.612f);
    check(HeavyHit,-1.10f);
    check(Death,-1.36f);
    check(Roll,-3.10f);
    check(EvadeForward,4.18f);
    check(EvadeLeft,0,4.18f);
    check(EvadeBack,-4.18f);
    check(EvadeRight,0,-4.18f);
    near(action(SkillK,.638f).forward,5.5f);
    near(action(SkillK,1.075f).forward,7.f);
    near(action(SkillH,.365f).forward,1.53f);
    near(action(SkillH,.835f).forward,2.60f);
    near(action(SkillL,.83f).height,2.25f);
    near(action(SkillL,1.303f).height,0);
    near(action(SkillD,0,1.78f).height,1.78f);
    near(action(SkillD,.57f).height,0);
    near(action(AirCombo,0,1.3f).height,1.3f);
    assert(action(AirCombo,2.14f,1.3f).height>1.3f);
    near(action(AirCombo,2.614f,1.3f).height,0);
    Motion m;
    m.begin(SkillK,3.f);
    near(m.advance(.638f).forward,3.f);
    near(m.advance(1.075f).forward,0.f);
    m.begin(SkillK);
    assert(m.advance(.3f).forward>0);
    m.begin(Hit);
    near(m.advance(0).forward,0.f);
    near(m.advance(.36f).forward,-.612f);
    m.begin(SkillK,0.f);
    near(m.advance(2.f).forward,0.f);
    PaladinReview::Driver driver;
    driver.x=driver.y=0.f;
    const PaladinReview::Cue cue{SkillK,1.f,0.f,0.f,0.f,90.f,-1.f,12};
    driver.step(cue,.9f);
    driver.step(cue,.9f);
    near(driver.x,7.f*Unit*.9f);
    near(driver.y,0.f);
    auto next=cue;
    next.cast=13;
    next.yaw=270.f;
    driver.step(next,.9f);
    near(driver.x,0.f);
    near(driver.y,0.f);
    std::puts("Paladin travel timing, distance, interrupted casts and pose handoff OK.");
}
