// Headless checks for the paladin's rigid mesh, brocade and moving cape.
#include "game/entity/PaladinDrape.h"
#include "render/entity/PaladinBrocade.h"
#include "render/entity/PaladinShield.h"
#include "render/entity/PaladinLance.h"
#include "render/entity/PaladinVisuals.h"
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
    float idle=0, run=0, settled=0, previousZ=0;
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
        const Vec yoke=load(nodes[Columns-1].Position)-load(nodes[0].Position);
        const float width=yoke.dot(f.shoulder);
        assert(std::abs(width-48*scale)<.02f);
        assert(span.dot(f.shoulder)>1.9f*width);
        Vec hem=load(nodes[Count-1-Columns/2].Position);
        // A pivot in place must not launch the skirt into the air.
        if (tick==180) assert(std::abs(hem.z-previousZ)<10*scale);
        previousZ=hem.z;
        float trail=(hem-pos).dot(f.back)/scale;
        if (tick==59) idle=trail;
        if (tick==80) run=trail;
        if (tick==155) settled=trail;
    }
    assert(run>idle+20 && run>settled+20);
}

static void checkLance() {
    CHARACTER player{};
    player.Object.Type=390;
    player.Class=GuestRole::ClassByte(GuestRole::Paladin);
    player.Weapon[0].Type=MODEL_SPEAR+10;
    assert(!UsesPaladinGear(player,0) && !UsesPaladinGear(player,1));
    player.Appearance=GuestRole::Paladin;
    assert(UsesPaladinGear(player,0) && UsesPaladinGear(player,1));
    player.Change=1;
    assert(!UsesPaladinGear(player,0) && !UsesPaladinGear(player,1));
    player.Change=0;
    for (int type : {-1, MODEL_SWORD+17, MODEL_SPEAR+2, MODEL_SPEAR+9}) {
        player.Weapon[0].Type=type;
        assert(!UsesPaladinGear(player,0) && UsesPaladinGear(player,1));
    }
    const auto& lance=PaladinLance::geometry();
    assert(lance.size()==320*3);
    float tip=0, rear=0;
    int tips=0;
    for (const auto& v:lance) {
        assert(std::isfinite(v.x+v.y+v.z));
        tip=std::max(tip,-v.y);
        rear=std::max(rear,v.y);
        if (-v.y>PaladinLance::Seat+.001f) {
            assert(v.x==0 && v.z==0 && -v.y==PaladinLance::Tip);
            ++tips;
        }
    }
    assert(tips==PaladinLance::Sides);
    assert(std::abs(tip+rear-229.92591f*1.12f)<.001f);
    assert(std::abs(PaladinLance::Seat+rear-229.92591f*.12f)<.001f);
}

static void checkPack(const char* tmp) {
    constexpr int n=PaladinBrocade::Size;
    ImageCodec::Image image;
    assert(!PaladinBrocade::readOverride(nullptr,image));
    const std::vector<unsigned char> rgb(n*n*3,155);
    for (int h : {n-1,n}) {
        auto* f=std::fopen(tmp,"w+b");
        assert(f && ImageCodec::WriteJpeg(f,n,h,rgb.data(),90));
        assert(PaladinBrocade::readOverride(f,image)==(h==n));
        if (h==n) {
            assert(image.pixels && image.width==n && image.height==n && image.channels==3);
            assert(image.pixels[0]==155);
            // The regular JPEG loader can repair missing end markers. Packs
            // should instead fall back when a download was interrupted.
            assert(std::fseek(f,-1,SEEK_END)==0);
            assert(std::fputc(0,f)!=EOF);
            assert(!PaladinBrocade::readOverride(f,image));
            assert(std::fseek(f,256*1024,SEEK_SET)==0);
            assert(std::fputc(0xff,f)!=EOF && std::fputc(0xd9,f)!=EOF);
            assert(!PaladinBrocade::readOverride(f,image));
        }
        std::fclose(f);
    }
}

int main(int argc,char** argv) {
    assert(argc==2);
    checkPack(argv[1]);
    checkLance();
    checkDrape(.85f);
    checkDrape(1.f);
    checkDrape(1.3f);
    Vec cloth{0,-3,10};
    Shin({0,0,60},{0,0,0}).resolve(cloth,{0,1,0});
    assert(cloth.y>=17);
    const auto& shield=PaladinShield::geometry();
    assert(shield.size()==1047*3);
    float width=0,bottom=0,top=0,rear=0,front=0;
    for (const auto& v:shield) {
        width=std::max(width,std::abs(v.p.x));
        bottom=std::min(bottom,v.p.y);
        top=std::max(top,v.p.y);
        rear=std::min(rear,v.p.z);
        front=std::max(front,v.p.z);
    }
    assert(std::abs(2*width-92.f)<.001f && std::abs(top-bottom-94.185f)<.001f);
    assert(std::abs(rear+13.3f)<.001f && std::abs(front-10.85f)<.001f);
    const auto pixels=PaladinBrocade::weave();
    constexpr int n=PaladinBrocade::Size;
    assert(pixels.size()==n*n*4);
    for (int i=3;i<n*n*4;i+=4) assert(pixels[i]==255);
    std::printf("Paladin visuals OK: %zu shield triangles, %zu lance triangles, %d cape triangles, %d nodes.\n",
                shield.size()/3,PaladinLance::geometry().size()/3,2*(Columns-1)*(Rows-1),Count);
}
