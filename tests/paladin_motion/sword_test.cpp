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

static void testRig(const char* path) {
    auto read=[&](Rig& rig, const std::vector<unsigned char>& data) {
        auto* f=std::fopen(path,"w+b");
        assert(f && std::fwrite(data.data(),1,data.size(),f)==data.size());
        std::rewind(f);
        const bool ok=rig.load(f);
        std::fclose(f);
        return ok;
    };
    Bytes bytes{'P','R','G','1',18,0,0,0};
    for (unsigned b:{2,3,4,5,10,11,12,17,18,19,25,26,27,28,34,35,36,37}) {
        const Rig::Pivot p{b,{b==27 ? 29.85f : 0.f,0,0},b==26 ? .8f : 1.f,1.f};
        const auto* raw=reinterpret_cast<const unsigned char*>(&p);
        bytes.insert(bytes.end(),raw,raw+sizeof(p));
    }
    Rig rig;
    assert(!rig.load(nullptr) && bytes.size()==440);
    assert(read(rig,bytes));
    near(rig.offsets[27].xyz[0],29.85f);
    float m[60*12];
    std::fill_n(m,60*12,1.f);
    rig.scaleSegments(m);
    for (int i=0;i<60*12;++i)
        near(m[i],i/12==26 && i%4==0 ? .8f : 1.f);
    // Invalid profiles must not replace a previously loaded one.
    for (int i:{0,4,8,32,439}) {
        auto bad=bytes;
        bad[i]^=0xff;
        assert(!read(rig,bad));
    }
    auto bad=bytes;
    bad.push_back(1);
    assert(!read(rig,bad));
    bad.resize(429);
    assert(!read(rig,bad));
    near(rig.offsets[27].xyz[0],29.85f);
}

int main(int argc,char** argv) {
    assert(argc==3);
    testRig(argv[1]);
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
    // A walking plant, a normal lateral jog, a wide step and a sprint
    // should all remain independently reachable at review speeds.
    for (int side:{-1,1}) {
        Gait lateral;
        for (int n=0;n<12;++n) lateral.step(side*3.10f*Unit*Tick,0,0,83);
        near(lateral.weights[(side>0 ? JogL : JogR)-Walk],ease((3.1f-1.78f)/2.67f));
        for (int n=0;n<12;++n) lateral.step(side*4.45f*Unit*Tick,0,0,83);
        near(lateral.weights[(side>0 ? WideL : WideR)-Walk],1.f);
    }
    Gait sprint;
    sprint.step(0,-7.69f*Unit*Tick,0,83);
    near(sprint.weights[Sprint-Walk],1.f);
    near(sprint.phase,7.69f*Unit*Tick/cycle(Sprint));
    State running, jump;
    for (int n=0;n<20;++n) {
        const float d=-4.45f*Unit*Tick;
        assert(running.advance(bank,{Jog},0,d));
        Cue cue=n<10 ? Cue{Jog} : Cue{Takeoff,(n-10)*15.f/(9*28)};
        assert(jump.advance(bank,cue,0,d));
        for (int i=0;i<3;++i) near(jump.current.root[i],running.current.root[i]);
        for (int bone:{0,2,3,4,5,6,10,11,12,13})
            for (int i=0;i<4;++i) near(jump.current.q[bone][i],running.current.q[bone][i]);
    }
    assert(jump.advance(bank,{Takeoff,.9f,54.f},0,-20.f));
    assert(!jump.gait.active);
    // The torso smooths through release and reaches its target two
    // ticks later. Elevation is never delayed by this blend.
    assert(jump.current.root[0]>Takeoff && jump.current.root[0]<Jog);
    near(jump.current.lift,54.f);
    assert(jump.advance(bank,{Takeoff,.95f,68.f},0,-20.f));
    assert(jump.advance(bank,{Takeoff,1.f,75.f},0,-20.f));
    near(jump.view(1).root(0),Takeoff);
    near(jump.current.lift,75.f);
    assert(jump.advance(bank,{Land,.4f}));
    assert(!jump.gait.active);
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
    // Identical pose, different ID. Height must not be delayed by the
    // action fade when a jump switches to an airborne guard.
    assert(state.advance(bank,{AirGuard,.5f,120.f}));
    near(state.view(1).root(2),210.5f);
    near(state.view(.5f).root(2),188.f);
    assert(state.advance(bank,{Land,.5f,0.f}));
    near(state.view(1).root(2),90.5f);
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
    std::puts("PRG1 validation and local scales, PLS1 validation, gait phase, interrupted fades, ground and lift checks OK.");
}
