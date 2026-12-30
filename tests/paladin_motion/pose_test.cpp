// Exercise the engine's private sampler directly, with a small predictable rig.
#include "game/entity/ObjectPose.cpp"
#include "pack_data.h"

using namespace Tests;

std::uintptr_t DAT_055c9e44=0, DAT_07d78068=0;

static void testSwordSelection() {
    ITEM_ATTRIBUTE items[32]{};
    CHARACTER c{};
    items[17].TwoHand=true;
    c.Weapon[0].Type=MODEL_SWORD+17;
    assert(!HasHeavySword(c));
    DAT_055c9e44=DAT_07d78068=reinterpret_cast<std::uintptr_t>(items);
    assert(HasHeavySword(c));
    c.Weapon[1].Type=MODEL_SHIELD;
    assert(!UsesSword(c));
    c.Weapon[0].Type=MODEL_SWORD+20;
    assert(!HasHeavySword(c));
    assert(UsesSword(c));
    c.Change=1;
    assert(!UsesSword(c));
    c.Change=0;
    c.Helper.Type=818;
    assert(!UsesSword(c));
    c.Helper.Type=-1;
    c.Weapon[1].Type=-1;
    assert(!UsesSword(c));
    c.Weapon[0].Type=MODEL_AXE+17;
    assert(!HasHeavySword(c));
    DAT_055c9e44=DAT_07d78068=0;
}

// The test model has no world rotation. All bone transforms use the client math.
void __cdecl Matrix_BuildFromEuler(float*,float* dest) {
    const float q[12]={1,0,0,0,0,1,0,0,0,0,1,0};
    std::memcpy(dest,q,sizeof(q));
}

int main(int argc,char** argv) {
    assert(argc==2);
    PaladinTracks::Bank bank;
    testSwordSelection();
    auto data=make();
    // Deliberately share a clip. The grip depends on action and weapon,
    // never on which clip happened to be installed first.
    for (int action:{3,4,15,16,23,25,39,78,79,80}) {
        addAlias(data,action,6);
        ++data[4];
    }
    assert(load(bank,data,argv[1]));

    BMD model{};
    model.NumActions=141;
    model.NumBones=60;
    model.BoneHead=20;
    static ModelAnimationAction info[141]{};
    static ModelAnimationBone bones[60]{};
    static ModelAnimationKeys keys[141]{};
    model.Actions=info;
    model.Bones=reinterpret_cast<std::uint8_t*>(bones);
    const float rest[]={8,9,10}, local[]={1,2,3}, identity[]={0,0,0,1,0,0,0};
    for (int i=0;i<141;++i) {
        info[i]={.3f,6,0,0};
        keys[i]={i ? local : rest,identity,0,0};
    }
    for (auto& bone:bones) {
        bone.Parent=-1;
        bone.Keys=keys;
    }
    float matrices[60][12]{},angles[3]{},head[3]{},parent[12]{},qs[60][4]{};
    auto animate=[&](PaladinLayer layer,int action,float time,int prior=-1) {
        model.CurrentAction=action;
        AnimateWithScratch(model,matrices[0],time,1.f,prior<0 ? action : prior,
                           angles,head,0,0,reinterpret_cast<char*>(qs),parent,layer);
    };
    PaladinLayer paladin{true,false,{},&bank,false};

    // The same model and action are also used by the ordinary knight.
    animate({false,false,{},&bank,false},6,2.1f);
    near(matrices[0][11],3);
    near(matrices[33][3],1);
    animate({true,false,{},nullptr,false},6,2.1f);
    near(matrices[0][11],3);
    near(matrices[33][3],1);

    animate(paladin,6,2.1f);
    near(matrices[0][11],103.5f);
    near(matrices[0][3],0);
    near(matrices[0][7],0);
    near(matrices[2][3],0);
    near(matrices[2][7],0);
    near(matrices[2][11],0);
    near(matrices[33][3],8);
    near(matrices[42][7],9);
    near(matrices[17][4],std::sin(.35f));
    near(matrices[36][4],std::sin(.35f));
    animate(paladin,6,2.35f);
    near(matrices[0][11],103.916667f); // sub-frame interpolation
    animate(paladin,6,.5f,44);
    near(matrices[0][11],.5f*(3.f+100.f+5.f/6)); // fallback to packed transition
    near(matrices[33][3],4.5f);

    head[0]=9;
    head[1]=25;
    animate(paladin,6,2.1f);
    near(matrices[20][4],std::sin(-25*.01745329252f));
    near(matrices[20][9],std::sin(-9*.01745329252f));
    info[26].LockPositions=1;
    model.BodyHeight=4;
    animate(paladin,26,2.5f);
    near(matrices[0][11],109);
    near(matrices[0][3],0);
    model.BodyHeight=0;

    animate(paladin,61,3);
    near(matrices[0][11],105);
    paladin.skill55=true;
    animate(paladin,61,3);
    near(matrices[0][11],3);
    paladin.skill55=false;
    animate(paladin,81,3);
    near(matrices[0][11],105);
    paladin.skill56=true;
    animate(paladin,81,3);
    near(matrices[0][11],3);
    paladin.skill56=false;
    paladin.mounted=true;
    animate(paladin,6,3);
    near(matrices[0][11],3);
    paladin.mounted=false;

    paladin.cast={1,.5f};
    animate(paladin,6,1);
    near(matrices[0][11],70);
    near(matrices[36][4],std::sin(.5f));
    paladin.cast={1,.04f};
    animate(paladin,6,3);
    near(matrices[0][11],.5f*(105+65.4f));
    paladin.cast={};
    animate(paladin,44,2.1f);
    near(matrices[0][11],3);
    near(matrices[33][3],1);
    PaladinLayer heavy=paladin;
    heavy.heavySword=true;
    for (int action:{3,4,6,15,16,23,25,26,39,78,79,80}) {
        animate(paladin,action,3);
        float reference[60][12];
        std::memcpy(reference,matrices,sizeof(reference));
        animate(heavy,action,3);
        const bool carry=action==4 || action==16 || action==25 ||
                         action==78 || action==79 || action==80;
        for (int bone=0; bone<60; ++bone) {
            // Of the six packed test channels, only the sword socket changes.
            const bool changed=std::memcmp(reference[bone],matrices[bone],sizeof(matrices[bone]))!=0;
            assert(changed==(carry && bone==33));
        }
    }
    heavy.cast={1,.5f};
    animate(heavy,4,3);
    near(matrices[33][4],std::sin(.5f));
    std::puts("Runtime action, socket, continuous sampling, root, head, skill, mount and fallback checks OK.");
}
