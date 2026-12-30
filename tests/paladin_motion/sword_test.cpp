#include "game/entity/PaladinSword.h"
#include "pack_data.h"

using namespace PaladinSword;
using namespace Tests;

static Bytes makeSword() {
    Bytes bytes{'P','L','S','1',46,0,60,0};
    for (int clip=0;clip<=Cut2;++clip) {
        append(bytes,clip); append(bytes,2); append(bytes,24); append(bytes,0);
        for (int b:PaladinTracks::SwordBones) bytes.push_back(b);
        for (int frame=0;frame<2;++frame) {
            append(bytes,(90+frame)*64);
            append(bytes,clip*64);
            append(bytes,-64*frame);
            for (int b:PaladinTracks::SwordBones) {
                (void)b;
                append(bytes,0); append(bytes,0); append(bytes,0);
                append(bytes,frame ? -32767 : 32767);
            }
        }
    }
    return bytes;
}

static bool readSword(Bank& bank,const Bytes& data,const char* path) {
    auto* f=std::fopen(path,"w+b");
    assert(f && std::fwrite(data.data(),1,data.size(),f)==data.size());
    assert(!bank.load(f)); // PLM1 does not accept a sword bank.
    const bool valid=bank.load(f,true);
    std::fclose(f);
    return valid;
}

int main(int argc,char** argv) {
    assert(argc==3);
    Bank bank;
    const auto original=makeSword();
    assert(readSword(bank,original,argv[1]));
    const auto* old=bank.find(Idle);
    for (int offset:{0,4,6,8,10,12,14,16,17,47,53}) {
        auto bad=original;
        bad[offset]^=0x7f;
        assert(!readSword(bank,bad,argv[1]));
        assert(old==bank.find(Idle));
    }
    auto bad=original;
    bad.pop_back();
    assert(!readSword(bank,bad,argv[1]));
    assert(!bank.find(46));
    for (int i=0;i<8;++i) {
        Gait g;
        const float a=i*Octant;
        g.step(5*std::sin(a),-5*std::cos(a),0.f,83);
        near(g.weights[i],1.f);
        near(g.phase,Tick*.87f);
    }
    Gait g;
    g.step(0,0,359*Radians,83);
    g.step(0,0,Radians,83);
    near(g.yaw,Radians);
    assert(g.amount>0.f && g.amount<=.48f);
    g.step(0,0,180*Radians,83);
    near(g.yaw,Radians+8.4f*Tick);
    for (int i=0;i<12;++i) g.step(0,0,g.yaw,83);
    near(g.amount,0.f);
    g=Gait{};
    g.step(5.f*std::sin(Octant*.5f),-5.f*std::cos(Octant*.5f),0.f,83);
    near(g.weights[0],.5f);
    near(g.weights[1],.5f);
    g=Gait{};
    g.step(0,-12.f/.9f,0.f,83);
    const float start=g.phase;
    assert(g.weights[0]>0.f && g.weights[Jog-Walk]>0.f);
    g.step(0,-15.f/.9f,0.f,83);
    assert(g.phase>start && g.phase<start+.11f);
    for (int i=0;i<10;++i) g.step(0,-48.f,0.f,83);
    assert(g.weights[Sprint-Walk]>.9f);
    for (int i=0;i<10;++i) g.step(-30.f,0.f,0.f,83);
    assert(g.weights[WideR-Walk]>.99f);
    State state;
    assert(state.advance(bank,{Walk,.25f}));
    near(state.progress,.25f);
    near(state.view(1).root(1),-.25f);
    near(state.view(1).root(2),90.25f);
    assert(state.advance(bank,{Jog,.75f}));
    near(state.progress,.75f);
    near(state.view(0).root(0),Walk);
    const float first=state.view(1).root(0);
    assert(first>Walk && first<Jog);
    assert(state.advance(bank,{Idle}));
    near(state.view(0).root(0),first);
    assert(state.view(1).root(0)<first && state.view(1).root(0)>Idle);
    assert(!state.advance(bank,{},0.f) && !state.view(0).b);
    assert(state.advance(bank,{Air,.5f,75.f},0.f));
    near(state.view(.5f).groundHeight(),165.5f);
    if (*argv[2]) {
        auto* file=std::fopen(argv[2],"rb");
        assert(file && bank.load(file,true));
        std::fclose(file);
        for (int i=0;i<=Cut2;++i) {
            const auto* c=bank.find(i);
            assert(c && c->frames>1 && c->stride==99);
            for (int f=0;f<c->frames;++f) {
                assert(state.advance(bank,{i,float(f)/(c->frames-1)},0));
                const auto view=state.view(.57f);
                assert(std::isfinite(view.groundHeight()) && view.groundHeight()>=view.root(2));
                for (int bone:PaladinTracks::SwordBones) {
                    float q[4];
                    assert(view.rotation(bone,q));
                    near(q[0]*q[0]+q[1]*q[1]+q[2]*q[2]+q[3]*q[3],1);
                }
            }
            if (locomotion(i)) {
                assert(c->frames==73);
                assert(std::equal(c->keys.begin(),c->keys.begin()+c->stride,c->keys.end()-c->stride));
            }
        }
        std::puts("PLS1 real bank: 46 clips, 24 joints, all gait seams and subframe samples OK.");
    }
    std::puts("PLS1 validation, gait phase, interrupted fades, ground and lift checks OK.");
}
