// Paired route, inbox and cape replay. Wall times cover the whole test tick,
// including both route implementations, random input and consistency checks.
#include "game/entity/PaladinDrape.h"
#include "net/PacketInbox.h"
#include "game/terrain/TowerGrid.h"
#include <array>
#include <chrono>
#include <ctime>
#include <thread>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <random>
#include <fstream>
#include <unistd.h>
#include <stdexcept>
using Clock=std::chrono::steady_clock;
using Bytes=PacketInbox::Bytes;
namespace TowerGrid { Surface floor{}; }
unsigned int BeforeRoute(int,int,int,int,unsigned char*,float);
unsigned int Path_FindRoute(int,int,int,int,unsigned char*,float);
using namespace PaladinCape;
static Frame pose(Vec pos, float yaw, float scale) {
    Vec side{std::cos(yaw),std::sin(yaw),0}, back{-side.y,side.x,0};
    auto joint=[&](float x,float y,float z) {
        return pos+(side*x+back*y+Vec{0,0,z})*scale;
    };
    return {joint(0,17,158),side,back,joint(0,0,110),
            {joint(-17,-5,58),joint(17,-5,58)},
            {joint(-20,10,12),joint(20,7,12)},pos.z+3*scale,scale};
}
struct Replay {
    std::mt19937 rng;
    PacketInbox inbox;
    Bytes pending,packet;
    unsigned long long frames=0,routes=0,successful=0,resets=0;
    ClothNode cloth[Count]{};
    unsigned pick(unsigned n) {return rng()%n;}
    void tick(unsigned tick) {
        // Simulated repeated motion, spikes of events and respawn positions.
        if (!(tick%1500)) {
            rng.seed(70901+tick/1500);
            for(auto& wall:TowerGrid::floor.wall)wall=pick(100)<(tick/1500%5)*8?12:0;
            inbox.Clear(); pending.clear();
        }
        TowerGrid::ClearOccupants();
        for(int i=0;i<int(tick%60);++i) {int x=148+pick(108);int y=pick(152);TowerGrid::Occupy(x,y);}
        const int n=tick%100==0?12:1;
        for(int i=0;i<n;++i){
            const int x=148+pick(108), y=pick(152);
            const int tx=x+int(pick(35))-17, ty=y+int(pick(35))-17;
            const float radius=pick(6);
            std::array<unsigned char,33> a,b; a.fill(tick&255);b=a;
            auto old=BeforeRoute(x,y,tx,ty,a.data(),radius);
            auto cur=Path_FindRoute(x,y,tx,ty,b.data(),radius);
            if(old!=cur||a!=b) throw std::runtime_error("path mismatch");
            ++routes; successful+=cur;
        }
        std::vector<Bytes> wanted;
        std::vector<bool> normalized;
        Bytes all;
        unsigned packets=tick%500==0?280:1+pick(4);
        for(unsigned i=0;i<packets;i++){
            std::uint8_t c=0xc1+pick(4);
            bool serial=c>=0xc3,wide=(c&1)==0;
            unsigned size=5+pick(wide?960:250);
            Bytes msg{c};
            if(wide)msg.push_back(size>>8);
            msg.push_back(size&255);
            if(serial) msg.push_back(tick&255);
            unsigned body=msg.size();
            while(msg.size()<size)msg.push_back(pick(256));
            all.insert(all.end(),msg.begin(),msg.end());
            if(serial){
                msg.erase(msg.begin()+2,msg.begin()+body);
                msg[0]=0xc1;msg[1]=msg.size()&255;
            }
            normalized.push_back(serial);
            wanted.push_back(std::move(msg));
        }
        for(unsigned p=0;p<all.size();){
            auto len=std::min(std::size_t(1+pick(377)),all.size()-p);
            pending.insert(pending.end(),all.data()+p,all.data()+p+len);
            if(!inbox.Split(pending))throw std::runtime_error("split");
            p+=len;
        }
        bool serial=false;
        for(unsigned i=0;i<packets;i++){
            if(!inbox.Pop(packet,serial)||normalized[i]!=serial||wanted[i]!=packet)
                throw std::runtime_error("packet mismatch");
            ++frames;
        }
        if(!pending.empty()||inbox.Pop(packet,serial))throw std::runtime_error("stale packet");
        const float t=tick%1500;
        Vec pos{20100.f+900.f*std::sin(.012f*t),7500.f+500.f*std::cos(.013f*t),30.f};
        auto f=pose(pos,.017f*t,1);
        if(!step(cloth,f,tick)) ++resets;
        for(auto& node:cloth){
            Vec p=load(node.Position);
            if(!std::isfinite(p.x+p.y+p.z)||p.z<f.floor-.01f||(p-f.collar).length()>186)
                throw std::runtime_error("cloth bounds");
        }
    }
};
static long long processNanos() {
    timespec now{};
    if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&now)) throw std::runtime_error("CPU clock");
    return now.tv_sec*1000000000LL+now.tv_nsec;
}
int main(int argc,char**argv) {
    if (argc<2) return 2;
    const unsigned seconds=std::atoi(argv[1]);
    if (!seconds || seconds>86400) return 2;
    bool fast=false, profile=false;
    for (int i=2;i<argc;++i) {
        if (!std::strcmp(argv[i],"fast")) fast=true;
        else if (!std::strcmp(argv[i],"cpu")) profile=true;
        else return 2;
    }
    Replay r;
    const auto start=Clock::now();
    std::vector<long> samples;
    samples.reserve(1500);
    std::vector<long> cpu;
    if (profile) cpu.reserve(1500);
    unsigned worstTick=0, slowBoth=0;
    long worstWall=-1, cpuAtWorst=0;
    // Counts are cumulative. Quantiles and outliers describe just the last window.
    printf("tick,elapsed_s,routes,successful,packets,resets,rss_kib,p50_us,p95_us,p99_us,max_us,over_50ms");
    if (profile) printf(",cpu_p99_us,cpu_max_us,cpu_over_50ms,both_over_50ms,worst_wall_tick,cpu_at_worst_wall_us");
    std::putchar('\n');
    for(unsigned t=0;t<seconds*25;++t){
        auto a=Clock::now();
        const auto before=profile ? processNanos() : 0;
        r.tick(t);
        const long used=profile ? (processNanos()-before)/1000 : 0;
        auto us=std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-a).count();
        samples.push_back(us);
        if (profile) {
            cpu.push_back(used);
            if (us>50000 && used>50000) ++slowBoth;
            if (us>worstWall) { worstWall=us; worstTick=t+1; cpuAtWorst=used; }
        }
        if(!fast)std::this_thread::sleep_until(start+std::chrono::milliseconds(40*(t+1)));
        if((t+1)%1500==0||t+1==seconds*25){
            std::sort(samples.begin(),samples.end());
            auto pct=[&](int n){return samples[((samples.size()-1)*n)/100];};
            long vm=0,rss=0;std::ifstream("/proc/self/statm")>>vm>>rss;
            printf("%u,%.3f,%llu,%llu,%llu,%llu,%ld,%ld,%ld,%ld,%ld,%zu",t+1,
             std::chrono::duration<double>(Clock::now()-start).count(),r.routes,r.successful,r.frames,r.resets,
             rss*sysconf(_SC_PAGESIZE)/1024,pct(50),pct(95),pct(99),samples.back(),
             static_cast<std::size_t>(samples.end()-std::upper_bound(samples.begin(),samples.end(),50000)));
            if (profile) {
                std::sort(cpu.begin(),cpu.end());
                printf(",%ld,%ld,%zu,%u,%u,%ld",cpu[(cpu.size()-1)*99/100],cpu.back(),
                       static_cast<std::size_t>(cpu.end()-std::upper_bound(cpu.begin(),cpu.end(),50000L)),
                       slowBoth,worstTick,cpuAtWorst);
                cpu.clear();
                slowBoth=0;
                worstWall=-1;
            }
            std::putchar('\n');
            fflush(stdout);samples.clear();
        }
    }
}
