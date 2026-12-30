#include "pack_data.h"
#include <limits>

using namespace Tests;
using namespace PaladinTracks;

static void checkAliases(const char* temp) {
    Bank bank;
    Bytes aliases={'P','L','M','1',4,0,60,0};
    addClip(aliases,0);
    const auto ref=aliases.size();
    addAlias(aliases,2,0);
    addAlias(aliases,3,2);
    addClip(aliases,201);
    assert(load(bank,aliases,temp));
    assert(bank.find(0) && bank.find(0)==bank.find(2) && bank.find(2)==bank.find(3));
    near(Sample(bank.find(201),.5f).rootZ(),70.f);
    for (int target:{2,3,201,255,65535}) {
        Bytes bad=aliases;
        bad[ref+2]=static_cast<unsigned char>(target);
        bad[ref+3]=static_cast<unsigned char>(target>>8);
        assert(!load(bank,bad,temp));
    }
    for (int pos:{0,4,6}) {
        Bytes bad=aliases;
        bad[ref+pos]=pos==0 ? 0 : 2; // duplicate slot, nonzero tracks, unknown flags
        assert(!load(bank,bad,temp));
    }
}

static bool checkPack(const char* path) {
    Bank bank;
    auto* f=std::fopen(path,"rb");
    if (!f) { std::perror(path); return false; }
    bool valid=bank.load(f);
    std::fclose(f);
    if (!valid) {
        std::fprintf(stderr,"Invalid PLM1 motion bank %s\n",path);
        return false;
    }
    int slots=0,n=0;
    for (int slot=0;slot<=CastBase+3;slot++) if (auto* clip=bank.find(slot)) {
        slots++;
        for (int i=0;i<=100;i++) {
            Sample pose(clip,i*.01f);
            assert(std::isfinite(pose.rootZ()));
            float q[4];
            for (int bone=0;bone<Bones;bone++) if (pose.rotation(bone,q)) {
                float norm=0;
                for (auto x:q) norm+=x*x;
                near(norm,1.f);
                n++;
            }
        }
    }
    std::printf("Motion bank OK. %d slots, %d interpolated rotations.\n",slots,n);
    return true;
}

int main(int argc,char** argv) {
    assert(argc>=2);
    Bank bank;
    assert(!bank.load(nullptr) && !bank.find(6));
    auto b=make();
    assert(load(bank,b,argv[1]));
    assert(!bank.find(-1) && !bank.find(1) && !bank.find(200) && !bank.find(600));
    const auto clip=bank.find(6);
    assert(clip && clip->frames==11 && bank.find(26)==clip);
    Sample p(clip,.35f);
    near(p.rootZ(),103.5f);
    float q[4]{};
    assert(!p.rotation(1,q) && !p.rotation(60,q) && !p.rotation(-1,q));
    assert(p.rotation(36,q));
    near(std::abs(q[2]),std::sin(.175f));
    near(std::abs(q[3]),std::cos(.175f));
    near(Sample(clip,1).rootZ(),110);
    near(Sample(clip,-100).rootZ(),100);
    near(Sample(clip,std::numeric_limits<float>::quiet_NaN()).rootZ(),100);
    near(Sample(clip,100).rootZ(),110);
    near(phase(2.5f,6,true),.5f);
    near(phase(3,6,false),.5f);
    near(phase(5,6,false,true),1);
    near(phase(100,1,true),0);
    near(castWeight(.04f),.5f);
    near(castWeight(.96f),.5f);
    near(castWeight(1),0);

    for (auto offset:{0,4,6,8,10,12,14,16,17}) {
        auto bad=b;
        bad[offset]=offset==17 ? 0 : 255;
        assert(!load(bank,bad,argv[1]));
    }
    for (std::size_t len:{0u,1u,8u,16u,30u,unsigned(b.size()-1)}) {
        Bytes bad(b.begin(),b.begin()+len);
        assert(!load(bank,bad,argv[1]));
    }
    auto bad=b;
    bad[30]=bad[31]=0; // first quaternion is zero
    assert(!load(bank,bad,argv[1]));
    bad=b;
    bad.push_back(0);
    assert(!load(bank,bad,argv[1]));
    assert(bank.find(6)==clip); // failed parse leaves prior data intact
    checkAliases(argv[1]);
    std::puts("PLM1 parsing, aliases, bounds, transactions and sampling OK.");
    if (argc>2 && argv[2][0] && !checkPack(argv[2])) return 1;
}
