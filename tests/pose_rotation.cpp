// Exercise the actual four-component test against the scalar engine function.
// The keys use ordinary float alignment, including misalignment for 16-byte loads.
#include "game/entity/ObjectPose.cpp"
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>

int main() {
    unsigned checked=0;
    auto check=[&](const float* a,const float* b) {
        const bool expected=Terrain_QuadEqual(a,b,0,0)!=0;
        assert(SameRotation(a,b)==expected);
        ++checked;
    };
    const float limit=.001f;
    const float inf=std::numeric_limits<float>::infinity();
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const float small=std::numeric_limits<float>::denorm_min();
    alignas(16) float storageA[8]{},storageB[8]{};
    std::uint32_t seed=8019;
    auto next=[&] {
        seed=1664525u*seed+1013904223u;
        return int(seed>>8)-0x800000;
    };
    for (int x=0;x<4;++x) for (int y=0;y<4;++y) {
        auto* a=storageA+x;
        auto* b=storageB+y;
        for (int i=0;i<4;++i) for (float value:{0.f,-0.f,small,inf,nan,
             std::nextafter(limit,0.f),limit,std::nextafter(limit,inf)}) {
            std::fill_n(a,4,0.f); std::fill_n(b,4,0.f);
            a[i]=value;
            check(a,b);check(b,a);
            a[i]=-value;
            check(a,b);check(b,a);
            b[i]=a[i];
            check(a,b);
            b[(i+1)%4]=1.f;
            check(a,b);
        }
        for (int n=0;n<8192;++n) {
            for (int i=0;i<4;++i) {
                a[i]=float(next())/8388608.f;
                b[i]=a[i]+float(next())*1.5e-10f;
            }
            check(a,b);
        }
    }
    std::printf("PASS %u scalar and packed rotation comparisons\n",checked);
}
