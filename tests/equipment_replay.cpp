// Exercise shipping equipment capture and replay. Record the data delivered to
// animation, skeleton, material and sprite consumers without a graphics device.
#include "stdafx.h"
#include "game/item/ArenaSupplies.h"
#include "render/material/MaterialVisuals.h"
#include "game/frame/RenderInterpolation.h"
#include "render/entity/EquipmentVisuals.h"
#include "game/terrain/Tower.h"
#include "game/item/ItemGlow.h"
#include <algorithm>
#include <cassert>
#include <ctime>
#include <cstdio>
#include <cstring>

static CHARACTER actors[400];
static BMD models[8];
static vec34_t transforms[4];
static PART_t parts[5];
static OBJECT item;
static float weight;
static bool continuous;
static FILE* logFile;
static unsigned meshesDrawn, spritesDrawn, animations;
static const MaterialVisualSample* material;
static int glow;
int SceneFlag = 5;
std::uintptr_t Models = reinterpret_cast<std::uintptr_t>(models);
std::uintptr_t CharactersClient = reinterpret_cast<std::uintptr_t>(actors);
alignas(16) char CharacterView[0x580];
alignas(16) char DAT_05826e18[3200], g_BoneScratch[9600];
float DAT_06989c9c_matrix[12], _DAT_005597c8;
float& DAT_06989c9c = DAT_06989c9c_matrix[0];

template<class T> static void record(const T& x) {
    if (logFile) assert(std::fwrite(&x, sizeof(x), 1, logFile) == 1);
}
float RenderInterpolation_Alpha() { return weight; }
bool RenderInterpolation_OwnerContinuous(const void*) { return continuous; }
bool RenderInterpolation_OwnerOffset(const void*, float* out) {
    out[0]=weight; out[1]=-weight; out[2]=.5f;
    return continuous;
}
void MaterialVisuals_Prepare(MaterialVisualSample& m,int id,bool,bool draw) {
    m.model=id; m.u=id*.1f; m.action=draw;
}
MaterialVisualScope::MaterialVisualScope(const MaterialVisualSample* m):previous(material){ material=m; }
MaterialVisualScope::~MaterialVisualScope(){ material=previous; }
int ItemGlow::Current(){ return glow; }
ItemGlow::Scope::Scope(int g):m_Saved(glow){ glow=g; }
ItemGlow::Scope::~Scope(){ glow=m_Saved; }
static void vec(const float* v) { for(int i=0;i<3;++i) record(v[i]); }
int CreateSprite(unsigned short t,float* p,float sc,float* l,intptr_t owner,float rot,int mode) {
    assert(Equipment_IsDrawing());
    ++spritesDrawn;
    record('S'); record(t); vec(p); record(sc); vec(l); record(owner); record(rot); record(mode);
    return 1;
}
void BMD_Animation(void* model,float* bones,float frame,unsigned prior,unsigned char action,
                   unsigned*,float*,char,char) {
    ++animations; record('A');record(*AsModel(model));record(frame);record(prior);record(action);
    record(DAT_06989c9c_matrix);
    std::memcpy(bones,DAT_06989c9c_matrix,48);
    DAT_05826e18[119]=31;
}
void Skeleton_Transform(void* model,float* bones,float*,float*,float*,char translate) {
    assert(Equipment_IsDrawing() && bones==reinterpret_cast<float*>(g_BoneScratch));
    record('B');record(*AsModel(model));record(g_BoneScratch);record(translate);record(_DAT_005597c8);
    AsModel(model)->BodyScale=-10;
    DAT_06989c9c=19;
    g_BoneScratch[9555]=31;
}
void RenderPartObjectEffect(intptr_t object,int model,float* light,float alpha,unsigned level,
                            unsigned char option,unsigned,unsigned flags) {
    assert(Equipment_IsDrawing() && material && material->model==model);
    ++meshesDrawn;
    record('M'); record(*AsObject(object));record(model);vec(light);record(alpha);
    record(level);record(option);record(flags);record(material->u);record(material->action);
    record(glow);record(ArenaSupplies::tintModel);
    AsObject(object)->Alpha=-1; light[0]=-1;
}
static CHARACTER* actor(int i) {
    return i==400 ? reinterpret_cast<CHARACTER*>(CharacterView):&actors[i];
}
static void begin() {
    Tower::ready=true;
    for(auto& m: models) m.BodyScale=1;
    for(int i=0;i<=400;++i) {
        auto& a=*actor(i);
        a.Object.Live=1; a.Object.Type=1; a.Object.Alpha=.875f; a.Object.Scale=1.125f;
        a.Object.BoneMatrices=transforms; a.Key=100+i;
    }
    for(int j=0;j<4;++j)
        for(int k=0;k<3;++k) transforms[j][k][k]=1;
}
static void capture(int n,int step,int mode,bool checking) {
    Equipment_BeginStep();
    float light[]{.25f,.5f,.875f}, offset[]{.5f,2,3}, p[]{3,7,step*.5f};
    for(int i=0;i<n;++i) {
        auto& a=*actor(i);
        if(checking) {
            if(i==1 && step%9==2) continue;
            if(i==0 && step%6==2) ++a.Object.InitialSceneFrame;
            a.Object.BoneMatrices=(i+step)%11 ? transforms:nullptr;
            a.Object.Position[0]=step*.75f;
            a.Object.Alpha=(i+step)%10 ? .8f:0;
        }
        Equipment_BeginCharacter(&a);
        int count=checking ? 1+((step/4+i)%4) : (mode==1 ? 1 : (mode==2 ? 3 : 0));
        for(int j=0;j<count;++j) {
            auto& part=parts[j];
            part.Type=10+j;
            part.LinkBone=j%4;
            part.CurrentAction=step/8;
            part.PriorAction=1;
            part.AnimationFrame=float(step%11);
            part.PriorAnimationFrame=.5f*(step%7);
            int id=j+2;
            auto& m=models[id];
            m.CurrentAction=(step/9)%3;
            m.BodyOrigin[0]=i*.125f;
            transforms[j%4][0][3]=step*.25f;
            std::memcpy(DAT_06989c9c_matrix,transforms[j%4],48);
            DAT_06989c9c_matrix[3]+=j+.25f;
            int stage=1<<((j==3 ? 0:j)%3);
            Equipment_SetStage(stage);
            if(checking) {
                std::memset(g_BoneScratch,(step+23*j+i)%251,sizeof(g_BoneScratch));
                item.Alpha=(i+j)*.25f;
            }
            glow=5+j; ArenaSupplies::tintModel=id;
            _DAT_005597c8=1+j*.25f;
            Equipment_AddMesh(id,&item,light,(step+j)%13 ? 1.f:.01f,2+step/17,4,9,1,
                checking && j==3 ? 0:reinterpret_cast<intptr_t>(&part),j%2,j==2 ? nullptr:offset);
            if(checking && (step+j)%3==0)
                Equipment_AddSprite(31+i,p,.5f,light,i,45,2);
        }
        if(mode==3 || checking) {
            Equipment_SetStage(4);
            Equipment_WingSprite(10,p,1,light,i,13,1);
        }
        Equipment_EndCharacter();
        if(checking && i==2 && step%7==0) Equipment_Invalidate(&a);
    }
}
static void draw(int n) {
    for(int i=0;i<n;++i)
        for(int stage:{1,2,4}) Equipment_Draw(actor(i),stage);
}
static void check() {
    for(int step=0;step<35;++step) {
        Tower::ready=step!=15;
        SceneFlag=step==19 ? 4:5;
        capture(step==5 ? 401:5,step,1,true);
        if(step==18) ++actors[2].Key;
        if(step==7) actors[4].Object.Live=0;
        if(step==26) ++actors[3].Object.InitialSceneFrame;
        if(step==12) Tower::ready=false;
        if(step==8) ++SceneFlag;
        glow=51; ArenaSupplies::tintModel=-1; _DAT_005597c8=2.375f;
        std::memset(g_BoneScratch,81,sizeof(g_BoneScratch));
        std::memset(DAT_05826e18,17,sizeof(DAT_05826e18));
        auto saved=models[2];
        float root[12]; std::memcpy(root,DAT_06989c9c_matrix,48);
        for(int pass=0;pass<4;++pass) {
            continuous=pass!=0;
            weight=pass==0 ? .2f : (pass==1 ? 0.f : (pass==2 ? .375f:1.f));
            draw(5);
            if(step==5) Equipment_Draw(actor(400),1);
            assert(!Equipment_IsDrawing() && glow==51 && ArenaSupplies::tintModel==-1 && !material);
            assert(!std::memcmp(root,DAT_06989c9c_matrix,48) && _DAT_005597c8==2.375f);
            assert(!std::memcmp(&models[2],&saved,sizeof(saved)));
            assert(std::all_of(std::begin(g_BoneScratch),std::end(g_BoneScratch),[](char v){return v==81;}));
            assert(std::all_of(std::begin(DAT_05826e18),std::end(DAT_05826e18),[](char v){return v==17;}));
        }
        actors[4].Object.Live=1;
    }
    assert(meshesDrawn>500 && animations>100 && spritesDrawn>100);
    std::printf("drawn %u meshes, %u animations, %u sprites\n",meshesDrawn,animations,spritesDrawn);
}
static double cpuTime() {
    timespec t{};
    assert(!clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t));
    return t.tv_sec * 1.e9 + t.tv_nsec;
}

int main(int argc,char** argv) {
    assert(argc==2);
    begin();
    if(std::strcmp(argv[1],"--bench")) {
        logFile=std::fopen(argv[1],"wb");assert(logFile);
        check();assert(!std::fclose(logFile)); return 0;
    }
    weight=.375f;continuous=true;
    int mode,pass;
    while(std::scanf("%d%d",&mode,&pass)==2) {
        for(int i=0;i<3;++i) capture(350,2,mode,false);
        auto start=cpuTime();
        for(int i=0;i<12;++i) {
            if(pass!=1) capture(350,2,mode,false);
            if(pass!=0) draw(350);
        }
        double ns=(cpuTime()-start)/12;
        std::printf("%.3f\n",ns); std::fflush(stdout);
    }
}
