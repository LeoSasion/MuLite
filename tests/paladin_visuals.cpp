// Headless checks for the paladin's rigid mesh, brocade and moving cape.
#include "game/entity/PaladinDrape.h"
#include "render/entity/PaladinBrocade.h"
#include "render/entity/PaladinShield.h"
#include <cassert>
#include <cstdio>

using namespace PaladinCape;

static Frame pose(Vec pos, float yaw, float scale) {
    Vec side{std::cos(yaw),std::sin(yaw),0}, back{-side.y,side.x,0};
    auto joint=[&](float x,float y,float z) {
        return pos+(side*x+back*y+Vec{0,0,z})*scale;
    };
    return {joint(0,17,158),side,back,joint(0,0,110),
            {joint(-17,-5,58),joint(17,-5,58)},
            {joint(-20,10,12),joint(20,7,12)},pos.z+3*scale,scale};
}

static void checkDrape(float scale) {
    ClothNode nodes[Count]{};
    Vec pos{20100,7500,30};
    float idle=0, run=0, settled=0;
    for (int tick=0;tick<300;++tick) {
        if (tick>=60 && tick<100) pos.y-=17.f*scale;
        if (tick==211) pos.x+=600;
        auto f=pose(pos,tick>=180 ? 3.14159f : 0.f,scale);
        bool continuous=step(nodes,f,tick);
        assert(continuous==(tick!=0 && tick!=211));
        assert((load(nodes[Columns/2].Position)-f.collar).length()<.01f);
        for (int i=0; i<Count; ++i) {
            Vec p=load(nodes[i].Position);
            assert((p-f.collar).length()<185*scale);
            assert(p.z>=f.floor-.01f);
            assert((nodes[i].Flags!=0)==(i<Columns));
        }
        Vec span=load(nodes[Count-1].Position)-load(nodes[Count-Columns].Position);
        assert(span.dot(f.shoulder)>30*scale);
        Vec hem=load(nodes[Count-1-Columns/2].Position);
        float trail=(hem-pos).dot(f.back)/scale;
        if (tick==59) idle=trail;
        if (tick==80) run=trail;
        if (tick==155) settled=trail;
    }
    assert(run>idle+20 && run>settled+20);
}

int main() {
    checkDrape(.85f);
    checkDrape(1.f);
    checkDrape(1.3f);
    Vec cloth{0,-3,10};
    Shin({0,0,60},{0,0,0}).resolve(cloth,{0,1,0});
    assert(cloth.y>=17);
    const auto& shield=PaladinShield::geometry();
    assert(shield.size()%3==0 && shield.size()<=600*3 && shield.size()>0);
    for (const auto& v:shield) {
        assert(std::abs(v.p.x)<=35 && std::abs(v.p.y)<=47 && std::abs(v.p.z)<=18);
    }
    const auto pixels=PaladinBrocade::weave();
    constexpr int n=PaladinBrocade::Size;
    assert(pixels.size()==n*n*4);
    for (int i=3;i<n*n*4;i+=4) assert(pixels[i]==255);
    std::printf("Paladin visuals OK: %zu shield triangles, %d cape triangles, %d nodes.\n",
                shield.size()/3,2*(Columns-1)*(Rows-1),Count);
}
