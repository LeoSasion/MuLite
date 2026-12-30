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
    return {joint(0,NeckOffset,170),side,back,joint(0,0,110),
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
            assert((nodes[i].Flags!=0)==(i==3 || i==12 || i==21));
        }
        Vec span=load(nodes[Count-1].Position)-load(nodes[Count-Columns].Position);
        const Vec yoke=load(nodes[Columns-1].Position)-load(nodes[0].Position);
        const float width=yoke.dot(f.shoulder);
        assert(std::abs(width-48*scale)<2.f*scale);
        Vec clasps=load(nodes[Columns-1-Clasp].Position)-load(nodes[Clasp].Position);
        assert((clasps-f.shoulder*(36*scale)).length()<.02f);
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

static void checkNeckAndStride() {
    static_assert(Columns==25 && Rows==21 && Count==525);
    Frame f=pose({0,0,0},0,1);
    ClothNode nodes[Count]{};
    const Weave weave;
    assert(weave.size<=Count*6);
    float movement=0;
    // Pitch the neck forward, keeping the world-facing direction fixed.
    f.neckBack={0,.8f,.6f};
    const Vec up=f.shoulder.cross(f.neckBack);
    for (int tick=0;tick<110;++tick) {
        if (tick==70) f.ankles[0]={-12,81,94};
        if (tick==73) f.ankles[0]={-20,10,12};
        step(nodes,f,tick);
        for (int c=0;c<Columns;++c) {
            const Vec s=weave.seam[c];
            const Vec goal=f.collar+f.shoulder*s.x+f.neckBack*s.y+up*s.z;
            const Vec p=load(nodes[c].Position);
            const float delta=(p-goal).length();
            if (pinned(c)) assert(delta<.001f);
            else {
                assert(delta<.96f);
                movement=std::max(movement,delta);
            }
            if (c==0 || c==Columns-1) {
                assert((p-f.collar).dot(up)<-9.f);
                assert((p-f.collar).dot(f.neckBack)<-4.f);
            }
        }
        for (int i=Columns;i<Count;++i) {
            const Vec p=load(nodes[i].Position);
            assert(std::isfinite(p.x+p.y+p.z));
            assert(p.z<=nodes[i-Columns].Position[2]+.001f);
            assert(p.z>=f.floor);
        }
    }
    assert(movement>.1f);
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
        assert(std::isfinite(v.p.x+v.p.y+v.p.z));
        tip=std::max(tip,-v.p.y);
        rear=std::max(rear,v.p.y);
        if (-v.p.y>PaladinLance::Seat+.001f) {
            assert(v.p.x==0 && v.p.z==0 && -v.p.y==PaladinLance::Tip);
            ++tips;
        }
    }
    assert(tips==PaladinLance::Sides);
    assert(std::abs(tip+rear-229.92591f*1.12f)<.001f);
    assert(std::abs(PaladinLance::Seat+rear-229.92591f*.12f)<.001f);
    // Every seam on the cone uses the same two endpoint normals on
    // both triangles. The cuff at the same ring keeps its hard edge.
    using namespace PaladinLance;
    int steel=0, rim=0;
    for (const auto& v:lance) {
        if (v.paint.surface!=Surface::Cone) {
            if (v.p.y==-Seat) ++rim;
            continue;
        }
        ++steel;
        const auto n=coneNormal(v.p);
        assert(std::abs(n.dot(n)-1.f)<1.e-5f);
        if (v.p.y==-Tip) {
            assert(n.x==0 && n.y==-1 && n.z==0);
            continue;
        }
        assert(v.p.y==-Seat && n.y<0 && n.dot({v.p.x,0,v.p.z})>0);
        assert(std::abs(n.dot(Point{0,-Tip,0}-v.p))<.0001f);
        int shared=0;
        for (const auto& other:lance) {
            if (other.paint.surface!=Surface::Cone) continue;
            const auto d=v.p-other.p;
            if (d.dot(d)<1.e-8f) ++shared;
        }
        assert(shared==2);
    }
    assert(steel==Sides*3 && rim>0);
}

static void checkPack(const char* tmp) {
    constexpr int n=PaladinBrocade::Size;
    ImageCodec::Image image;
    assert(!PaladinBrocade::readOverride(nullptr,image));
    constexpr int hd=PaladinBrocade::FineSize;
    const std::vector<unsigned char> rgb(hd*hd*3,155);
    for (int h : {n-1,n,n+1,hd}) {
        const int w=h==hd ? hd : n;
        auto* f=std::fopen(tmp,"w+b");
        assert(f && ImageCodec::WriteJpeg(f,w,h,rgb.data(),90));
        assert(PaladinBrocade::readOverride(f,image)==(h==w));
        if (h==w) {
            assert(image.pixels && image.width==w && image.height==h && image.channels==3);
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

static void checkLighting() {
    using PaladinLighting::Light;
    using V=PaladinLighting::Vec;
    auto luminance=[](V rgb) {
        for (float c : {rgb.x,rgb.y,rgb.z}) assert(c>=0 && c<=1);
        return rgb.dot({.22f,.69f,.09f});
    };
    // A dark cyan floor tile and a brighter walkway in the same map.
    const V low{.013f,.141f,.139f}, high{.576f,.670f,.665f};
    const Light dark({630,-777,498},low), bright(dark.eye,high);
    const Light turned({-174,985,498},low), fire(dark.eye,{4,2,.3f});
    const V p{0,0,100}, n{0,1,0};
    auto cloth=dark.fabric(p,n,.5f);
    assert(cloth.x>.28f && cloth.x<.62f && cloth.y>cloth.x);
    assert(luminance(bright.fabric(p,n,.5f))>luminance(cloth)+.2f);
    assert(std::abs(luminance(turned.fabric(p,n,.5f))-luminance(cloth))<.1f);
    assert(luminance(fire.fabric(p,{},1))>0);
    for (const auto* mesh : {&PaladinLance::geometry(),&PaladinShield::geometry()}) {
        float total=0, gain=0, shift=0;
        for (std::size_t i=0;i<mesh->size();i+=3) {
            const auto* face=mesh->data()+i;
            const V at=face[0].p;
            const V unit=face[0].paint.surface==PaladinLighting::Surface::Cone
                         ? PaladinLance::coneNormal(at) : (face[1].p-at).cross(face[2].p-at).unit();
            assert(unit.dot(unit)>.99f);
            const auto paint=face[0].paint;
            const float base=luminance(dark.rigid(at,unit,paint));
            assert(std::abs(base-luminance(dark.rigid(at,unit*(-1.f),paint)))<1.e-5f);
            total+=base;
            gain+=luminance(bright.rigid(at,unit,paint))-base;
            shift+=std::abs(luminance(turned.rigid(at,unit,paint))-base);
            luminance(fire.rigid(at,unit,paint));
        }
        // Darker in shadow; reflections move even on a stationary mesh.
        assert(total>0 && gain>.28f*total && shift>.1f*total);
    }
}

int main(int argc,char** argv) {
    assert(argc==2);
    checkPack(argv[1]);
    checkLance();
    checkLighting();
    checkNeckAndStride();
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
