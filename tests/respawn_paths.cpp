// Real tower floor. Rebuild successive route prefixes from a changing
// collision snapshot, as after returning from a fight and respawning.
#include "stdafx.h"
#include "game/terrain/TowerGrid.h"
#include "game/terrain/TowerFloor.h"
#include <array>
#include <cassert>
#include <cstdio>
#include <random>
float FloatZero;
unsigned int BeforeRoute(int,int,int,int,unsigned char*,float);

int main(int argc,char**argv) {
    assert(argc==3);
    TowerFloor::Data map;
    FILE* file=std::fopen(argv[1],"rb");
    assert(file && TowerFloor::Read(file,map));
    std::fclose(file);
    TowerGrid::Load(map);
    const int cycles=std::atoi(argv[2]);
    assert(cycles>0);
    int total=0, successes=0, segmented=0, retries=0;
    for(unsigned seed : {13u,89u,1701u,8910u,39004u,45007u,60013u,99991u}) {
        std::mt19937 gen(seed);
        auto pick=[&](int n) { return int(gen()%n); };
        for (int rep=0;rep<cycles;++rep) {
            int sx=203+pick(4), sy=72+pick(7);
            int tx=199+pick(12), ty=84+pick(11);
            if(rep%4==0) {
                tx=162+pick(86);
                ty=1+pick(138);
            } else if(rep%4==1) {
                tx=204; ty=85;
            }
            std::array<unsigned char,33> route;
            route.fill(BYTE(gen()));
            for (int pass=0; pass<5; ++pass) {
                TowerGrid::ClearOccupants();
                // A moving group can occupy the last planned step. Sometimes
                // every neighbour of the corrected tile has become occupied.
                if(pass==1 || pass==3) {
                    if(route[2]>1 && route[2]<=15) {
                        int k=1+pick(route[2]-1);
                        TowerGrid::Occupy(route[3+k],route[18+k]);
                    }
                    for (int i=0;i<35;++i) TowerGrid::Occupy(sx+pick(11)-5,sy+pick(11)-5);
                    if(pass==3 && !(rep%3)) {
                        for(int i=-1;i<=1;++i) for(int j=-1;j<=1;++j)
                            if(i||j) TowerGrid::Occupy(sx+i,sy+j);
                        TowerGrid::Occupy(tx,ty);
                    }
                }
                const float radii[]{0,0.5f,1.5f,2,5};
                float radius=pass==2?radii[pick(5)]:0;
                auto expected=route, unchanged=route;
                unsigned a=BeforeRoute(sx,sy,tx,ty,expected.data(),radius);
                unsigned b=Path_FindRoute(sx,sy,tx,ty,route.data(),radius);
                ++total;
                assert(a==b && expected==route);
                if(!b) {
                    assert(route==unchanged);
                    ++retries;
                    continue;
                }
                ++successes;
                assert(!route[0] && !route[1] && route[2]>=2 && route[2]<=15);
                assert(route[3]==sx && route[18]==sy);
                for(int i=1;i<route[2];++i) {
                    int dx=std::abs(route[3+i]-route[3+i-1]);
                    int dy=std::abs(route[18+i]-route[18+i-1]);
                    assert(std::max(dx,dy)==1);
                }
                if(route[2]==15) ++segmented;
                if(pass==1||pass==2) {
                    int cursor=1+pick(route[2]-1);
                    sx=route[3+cursor];
                    sy=route[18+cursor];
                }
            }
        }
        std::printf("seed=%u tests=%d successful=%d failed_with_path_unchanged=%d full_prefixes=%d\n",
                    seed,total,successes,retries,segmented);
        std::fflush(stdout);
    }
    assert(total==cycles*40 && successes+retries==total && retries && segmented);
    std::puts("PASS identical status and all 33 path bytes on every query");
}
