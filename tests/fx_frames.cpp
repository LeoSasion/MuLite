// Replay the real interpolation and trail paths up to the backend boundary.
// No GPU, game assets, server or SDL window required.
#include "stdafx.h"
#include "render/RenderState.h"
#include "render/BufferedDraw.h"
#include "game/terrain/Tower.h"
#include "game/frame/RenderInterpolation.cpp"  // exercise internal ApplyFx
#include "render/entity/PaladinVisuals.cpp"  // exercise internal DrawShieldCast
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <vector>

CUserSettings gUserSettings;
static PaladinCast::Pose spell{};
PaladinCast::Pose PaladinCast::Get(const CHARACTER*) { return spell; }
void GL_SetAlphaTest(char mode) { assert(mode==0); }
void GL_DisableDepthWrites() {}
void GL_DisableCullFace() {}

int SceneFlag = 5;
DWORD EnableMainRender = 1, LoadingWorld = 0;
std::uintptr_t Models = 1, g_TrailOwner[100]{};
OBJECT Effects[kEffectPoolSize]{}, Boids[TowerBatCount]{}, Butterfles[10]{}, Planes[100]{};
JOINT Joints[kJointPoolSize]{};
PARTICLE Particles[kParticlePoolSize]{};
alignas(4) char g_RenderPool_07c608a8[100 * 0x2f0]{};

// Observable storage accessed by the real draw-time save/restore pass.
std::uintptr_t CharactersClient=0;
alignas(8) char CharacterView[0x580]{};
alignas(8) unsigned char Items[1000*GROUND_ITEM_STRIDE]{};
char DAT_05826e18[200*0x10], g_BoneScratch[200*0x30];
float DAT_06989c9c_matrix[12], &DAT_06989c9c=DAT_06989c9c_matrix[0];
float _DAT_005597c8, ObjectSelect_Angle, _DAT_07ea9530, _DAT_07ea9534, ObjectSelect_HeadAngle;
short ObjectSelect_Type, ObjectSelect_PriorAction;
int ObjectSelect_AnimationFrame, ObjectSelect_PriorAnimationFrame;
namespace ResourceTables { std::size_t ModelCount() { return 0; } }
namespace RenderProfile {
InterpolationScope::InterpolationScope(InterpolationWork kind) : work(kind), measured(false) {}
InterpolationScope::~InterpolationScope() = default;
}

namespace RenderState {
static Fixed state;
const Fixed& Get() { return state; }
Fixed& Mutable() { return state; }
}

namespace {
using BufferedDraw::Vertex;
constexpr int W = 320, H = 200;
unsigned char pixels[H][W][3];
CHARACTER owner[2]{};
FILE* trace;
int additive, texture;
int submitted;

void Record(const void* p, size_t bytes) {
    if (trace && fwrite(p,1,bytes,trace)!=bytes) std::abort();
}
template<class T> void Put(void* p, int offset, T value) {
    memcpy(static_cast<unsigned char*>(p)+offset,&value,sizeof(value));
}

// Fixed procedural texture to expose UV, diagonal, fade, order and blend changes.
void Triangle(const Vertex& a, const Vertex& b, const Vertex& c) {
    const auto p = a.position, q = b.position, r = c.position;
    const float d = (q[1]-r[1])*(p[0]-r[0])+(r[0]-q[0])*(p[1]-r[1]);
    if (std::abs(d)<1.e-6f) return;
    const int x0 = std::max(0,int(std::min({p[0],q[0],r[0]})));
    const int x1 = std::min(W-1,int(std::max({p[0],q[0],r[0]})));
    const int y0 = std::max(0,int(std::min({p[1],q[1],r[1]})));
    const int y1 = std::min(H-1,int(std::max({p[1],q[1],r[1]})));
    for (int y=y0;y<=y1;++y) for (int x=x0;x<=x1;++x) {
        const float dx=x+.5f-r[0],dy=y+.5f-r[1];
        const float i=((q[1]-r[1])*dx+(r[0]-q[0])*dy)/d;
        const float j=((r[1]-p[1])*dx+(p[0]-r[0])*dy)/d, k=1-i-j;
        if (std::min({i,j,k})<0) continue;
        const float u=i*a.uv[0]+j*b.uv[0]+k*c.uv[0];
        const float v=i*a.uv[1]+j*b.uv[1]+k*c.uv[1];
        const float alpha=spell.op ? 1.f : (1-.85f*std::abs(2*v-1))*(.9f-.3f*u);
        for (int ch=0;ch<3;++ch) {
            auto& dst=pixels[y][x][ch];
            const float tint=(spell.op || (texture-0x48d)==ch) ? 255.f : 175.f;
            const float src=(i*a.color[ch]+j*b.color[ch]+k*c.color[ch])*tint;
            dst=std::clamp(int(dst*(additive ? 1 : 1-alpha)+src*alpha),0,255);
        }
    }
}

void Populate(int n, int tick, int count) {
    auto* p = g_RenderPool_07c608a8+n*0x2f0;
    p[0]=1;
    const int row=n%6, t=tick%91;
    g_TrailOwner[n]=reinterpret_cast<uintptr_t>(&owner[(n/6)%2]);
    Put(p,4,row); Put(p,12,1+n/6); Put(p,16,count);
    Put(p,20,.32f+.09f*row); Put(p,24,.9f-.06f*row); Put(p,28,.98f-.004f*t);
    for (int i=0;i<count;++i) {
        float a=.078f*i+.043f*t+.21f*row;
        for (int side=0;side<2;++side) {
            int off=32+360*side+i*12;
            Put(p,off,12.f+(n/6%2)*148+i*4.5f+side*std::cos(a)*5);
            Put(p,off+4,10.f+row*32+11*std::sin(a)+(side ? 11.f : -3.f));
            Put(p,off+8,3.f*std::cos(a));
        }
    }
}

void SaveFrame(int tick) {
    char filename[64];
    std::snprintf(filename,sizeof(filename),"frame%03d.ppm",tick);
    FILE* fp=fopen(filename,"wb");
    if (!fp || fprintf(fp,"P6\n%d %d\n255\n",W,H)<0 ||
        fwrite(pixels,1,sizeof(pixels),fp)!=sizeof(pixels) || fclose(fp)) std::abort();
}

void Frame(int tick) {
    memset(pixels,0,sizeof(pixels));
    const int cycle=tick%32;
    SceneFlag=cycle==9 ? 3 : 5;
    LoadingWorld=cycle==22 ? 31 : 0;
    EnableMainRender=cycle!=24;
    Tower::ready=cycle!=5;
    if (cycle==18) RenderFxSnapshots_New(&Effects[0]);
    Effects[0].Position[2]+=1; // beginning-of-step bytes can differ from previous end
    RenderFxSnapshots_BeginStep();
    if (cycle==6) RenderFxSnapshots_Reset();
    if (cycle==12) ++Models;
    if (cycle==16) RenderFxSnapshots_New(&Joints[0]);
    for (int n : {0,1,2,3,4,5,6,7,8,9,10,11,99}) {
        Populate(n,tick,1+(tick+n*7)%30);
        if (n==99 && cycle%5==0) g_RenderPool_07c608a8[n*0x2f0]=0;
    }
    for (OBJECT* p : {&Effects[0],&Boids[0],&Butterfles[9],&Planes[99]}) {
        p->Live=1;
        p->Type=(cycle==2 ? 5 : 7);
        p->Teleport=cycle==13;
        p->Position[0]=2.f*tick;
        p->Angle[0]=float(357+tick%8);
    }
    Joints[0].Live=1;
    Joints[0].NumTails=tick%9;
    Put(&Joints[0],offsetof(JOINT,Tails),float(tick));
    auto& particle=Particles[kParticlePoolSize-1];
    particle.Live=cycle!=19;
    Put(&particle,16,float(cycle==15 ? 10000 : cycle));
    RenderFxSnapshots_EndStep();
    if (cycle==4) RenderFxSnapshots_New(&particle);
    if (cycle==8) Put(&Joints[0],0x40,55);
    if (cycle==20) Populate(20,tick,10); // extra draw-time live slot
    if (cycle==21) g_RenderPool_07c608a8[20*0x2f0]=0;
    fraction=(tick%5)*.25f;
    ApplyFx();
    for (int d=0;d<int(RenderFxPool::Count);++d) {
        auto pool=RenderFxPool(d);
        for (int n=0;n<RenderFxSnapshots_Count(pool);++n) {
            RenderFxView v;
            if (!RenderFxSnapshots_Read(pool,n,v)) continue;
            Record(&d,sizeof(d)); Record(&n,sizeof(n));
            Record(&v.continuous,sizeof(v.continuous));
            for (const unsigned char* p : {v.previous,v.current,(const unsigned char*)v.slot})
                Record(p,v.bytes);
        }
    }
    submitted=0;
    Trail_RenderAll();
    BufferedDraw::Flush();
    assert(submitted>0);
    auto last=BufferedDraw::CaptureAttributes();
    Record(&last,sizeof(last));
    SaveFrame(tick);
}

// Reuse a slot while its old pose and bones are saved. A stale restore
// changes both the next frame's ribbon and the observed pool bytes.
void RestoreFrames() {
    Models=0; SceneFlag=5; LoadingWorld=0; EnableMainRender=1; Tower::ready=true;
    vec34_t bones[2]{};
    auto& object=Effects[2];
    object.BoneMatrices=bones;
    SceneObjects::RegisterBones(&object,bones,sizeof(bones));
    OBJECT prop{};
    SceneObjects::Register(&prop);
    for (int step=0;step<8;++step) {
        const int live=step%2 ? 4200 : 300;
        for (int i=0;i<kParticlePoolSize;++i) {
            Particles[i].Live=i<live;
            Particles[i].Position[0]=float(i);
        }
        object.Live=1;
        object.Position[0]=bones[0][0][0]=prop.Position[0]=7;
        for (int n=0;n<12;++n) Populate(n,step,19);
        RenderDerivedState_Begin();
        RenderDerivedState_SaveObject(&prop);
        prop.Position[0]=15;
        RenderDerivedState_SaveObject(&prop); // duplicate must not overwrite the saved pose
        if (step==2) { SceneObjects::Unregister(&prop); SceneObjects::Register(&prop); }
        object.Position[0]=bones[0][0][0]=9;
        if (step&1) RenderFxSnapshots_New(&object);
        if (step==4) SceneObjects::UnregisterBones(&object);
        for (int i=0;i<live;++i) {
            if ((i+step)%5==0) RenderFxSnapshots_New(&Particles[i]);
            Particles[i].Position[0]+=1;
        }
        for (int n=0;n<12;++n) {
            char* slot=g_RenderPool_07c608a8+0x2f0*n;
            if ((n+step)%3==0) RenderFxSnapshots_New(slot);
            Populate(n,step+18,11);
        }
        if (step==6) RenderDerivedState_Cancel();
        if (step==7) Tower::ready=false;
        RenderDerivedState_End();
        Tower::ready=true;
        const bool canceled=step>=6;
        assert(prop.Position[0]==(canceled || step==2 ? 15 : 7));
        assert(object.Position[0]==(canceled || (step&1) ? 9 : 7));
        assert(bones[0][0][0]==(canceled || (step&1) || step==4 ? 9 : 7));
        if (step==4) SceneObjects::RegisterBones(&object,bones,sizeof(bones));
        for (int i=0;i<live;++i)
            assert(Particles[i].Position[0]==float(i+(canceled || (i+step)%5==0)));
        Record(Particles,live*sizeof(PARTICLE));
        Record(bones,sizeof(bones));
        memset(pixels,0,sizeof(pixels));
        Trail_RenderAll();
        BufferedDraw::Flush();
        SaveFrame(44+step);
    }
    SceneObjects::Unregister(&prop);
    SceneObjects::UnregisterBones(&object);
    object.BoneMatrices=nullptr;
}

void CastFrames() {
    CHARACTER hero{};
    int n=32;
    for (int op : {1,2,3}) for (int i=0;i<4;++i) {
        memset(pixels,0,sizeof(pixels));
        spell={op,(op==1 ? .12f : op==2 ? .32f : .60f)+i*.08f};
        hero.Object.Alpha=1.f-i*.12f;
        hero.Object.Angle[2]=i*79.f;
        submitted=0;
        DrawShieldCast(hero);
        BufferedDraw::Flush();
        assert(submitted>0);
        SaveFrame(n++);
    }
}

void Benchmark() {
    Tower::ready=true;
    fraction=.5f;
    for (int percent : {0,1,20,100}) {
        for (int d=0;d<int(RenderFxPool::Count);++d) {
            void* starts[]={Effects,Joints,Particles,Boids,Butterfles,g_RenderPool_07c608a8,Planes};
            const size_t sizes[]={sizeof(OBJECT),sizeof(JOINT),sizeof(PARTICLE),sizeof(OBJECT),
                                  sizeof(OBJECT),0x2f0,sizeof(OBJECT)};
            for (int i=0;i<RenderFxSnapshots_Count(RenderFxPool(d));++i)
                static_cast<unsigned char*>(starts[d])[i*sizes[d]]=(i%100<percent);
        }
        const int loops=percent==100 ? 40 : 200;
        auto capture=[](){ RenderFxSnapshots_BeginStep(); RenderFxSnapshots_EndStep(); };
        for (int i=0;i<5;++i) { capture(); ApplyFx(); }
        auto start=clock();
        for (int i=0;i<loops;++i) capture();
        auto mid=clock();
        for (int i=0;i<loops;++i) ApplyFx();
        auto end=clock();
        const double us=1.e6/CLOCKS_PER_SEC/loops;
        std::printf("capture-%d %.4f\napply-%d %.4f\n",percent,(mid-start)*us,percent,(end-mid)*us);
    }
    Models=0;
    for (int d=0;d<int(RenderFxPool::Count);++d) {
        auto kind=RenderFxPool(d);
        for (int i=0;i<RenderFxSnapshots_Count(kind);++i) {
            RenderFxView v;
            if (RenderFxSnapshots_Read(kind,i,v)) v.slot[0]=0;
        }
    }
    for (int live : {96,2048}) {
        for (int i=0;i<live;++i) Particles[i].Live=1;
        for (int births : {0,4,128}) {
            constexpr int loops=160;
            auto start=clock();
            for (int i=0;i<loops;++i) {
                RenderDerivedState_Begin();
                for (int j=0;j<births;++j) {
                    int index=(i*7+j*31)%live;
                    if (j%2) index+=live;
                    RenderFxSnapshots_New(&Particles[index]);
                }
                RenderDerivedState_End();
            }
            std::printf("restore-%d-%d %.4f\n",live,births,(clock()-start)*1.e6/CLOCKS_PER_SEC/loops);
        }
    }
    for (int count : {2,10,29}) {
        for (int n=0;n<100;++n) Populate(n,0,count);
        auto start=clock();
        constexpr int loops=500;
        for (int i=0;i<loops;++i) { Trail_RenderAll(); BufferedDraw::Flush(); }
        std::printf("trails-%d %.4f\n",count,(clock()-start)*1.e6/CLOCKS_PER_SEC/loops);
    }
    CHARACTER hero{};
    hero.Object.Alpha=1;
    for (int op : {1,2,3}) {
        spell={op,op==3 ? .71f : .42f};
        constexpr int loops=10000;
        auto start=clock();
        for (int i=0;i<loops;++i) {
            hero.Object.Angle[2]=float(i%360);
            DrawShieldCast(hero);
            BufferedDraw::Flush();
        }
        std::printf("cast-%d %.4f\n",op,(clock()-start)*1.e6/CLOCKS_PER_SEC/loops);
    }
}
}

void GL_SetBlendAdditive() { BufferedDraw::Flush(); additive=1; Record(&additive,sizeof(additive)); }
void GL_SetBlendSrcAlpha() { BufferedDraw::Flush(); additive=0; Record(&additive,sizeof(additive)); }
void GL_BindTextureSlot(int id) { BufferedDraw::Flush(); texture=id; Record(&texture,sizeof(texture)); }

namespace BufferedDraw::Backend {
bool Initialize() { return true; }
void Submit(unsigned mode, const Vertex* v, size_t count) {
    assert(mode==7 && count%4==0);
    submitted+=count;
    if (!trace) return;
    Record(&mode,sizeof(mode)); Record(&count,sizeof(count)); Record(v,count*sizeof(*v));
    for (size_t i=0;i<count;i+=4) {
        Vertex quad[4];
        std::memcpy(quad,v+i,sizeof(quad));
        if (spell.op) for (auto& corner:quad) {
            auto* p=corner.position;
            p[0]=160+.67f*p[0];
            p[1]=135+.32f*p[1]-.57f*p[2];
        }
        Triangle(quad[0],quad[1],quad[2]);
        Triangle(quad[0],quad[2],quad[3]);
    }
}
}

int main(int argc,char**) {
    owner[1].Level=12;
    if (argc>1) { Benchmark(); return 0; }
    trace=fopen("fx.trace","wb");
    if (!trace) return 1;
    for (int i=0;i<32;++i) Frame(i);
    RestoreFrames();
    CastFrames();
    return fclose(trace)!=0;
}
