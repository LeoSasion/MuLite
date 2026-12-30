#pragma once
#include "game/entity/PaladinTracks.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

namespace Tests {
using Bytes=std::vector<unsigned char>;
inline void append(Bytes& b,int v) {
    b.push_back(static_cast<unsigned char>(v));
    b.push_back(static_cast<unsigned char>(static_cast<unsigned>(v)>>8));
}
inline void addClip(Bytes& b,int slot) {
    append(b,slot); append(b,11); append(b,6); append(b,0);
    for (int x:{0,2,17,20,33,36}) b.push_back(static_cast<unsigned char>(x));
    // Linear root and axial rotations. Alternating signs exercise shortest
    // path interpolation across two encodings of the same orientation.
    for (int f=0;f<11;f++) {
        append(b,64*((slot==201 ? 65 : 100)+f));
        for (int j:{0,2,17,20,33,36}) {
            float a=j==20 || j==0 || j==2 ? 0 : .05f*f;
            float factor=f%2 ? -32767.f : 32767.f;
            append(b,0); append(b,0);
            append(b,int(std::lround(factor*std::sin(a))));
            append(b,int(std::lround(factor*std::cos(a))));
        }
    }
}
inline void addAlias(Bytes& b,int slot,int source) {
    append(b,slot); append(b,source); append(b,0); append(b,1);
}
inline Bytes make() {
    Bytes b={'P','L','M','1',5,0,60,0};
    addClip(b,6);
    addAlias(b,26,6);
    addClip(b,61);
    addAlias(b,81,6);
    addClip(b,201);
    return b;
}
inline bool load(PaladinTracks::Bank& bank,const Bytes& b,const char* path) {
    FILE* f=std::fopen(path,"w+b");
    assert(f);
    if (!b.empty()) assert(std::fwrite(b.data(),b.size(),1,f)==1);
    bool ok=bank.load(f);
    assert(std::fclose(f)==0);
    return ok;
}
inline void near(float a,float b) {
    if (!(std::abs(a-b)<.001f)) {
        std::fprintf(stderr,"Failed %f vs %f\n",a,b);
        assert(false);
    }
}
}
