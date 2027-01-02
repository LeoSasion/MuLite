// Linux/libstdc++ only. Run one implementation in a fresh process, without
// the dual replay's live-slot copies. Inspect retained sizes after each
// capture, including growth, retirements and Reset. No production hooks.
#include "game/frame/RenderFxSnapshots.cpp"
#include <sys/resource.h>
#include <unistd.h>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <new>
#include <numeric>
#include <thread>
#include <type_traits>

int SceneFlag=5;
DWORD EnableMainRender=1, LoadingWorld=0;
std::uintptr_t Models=0;
OBJECT Effects[kEffectPoolSize]{}, Boids[TowerBatCount]{}, Butterfles[10]{}, Planes[100]{};
JOINT Joints[kJointPoolSize]{};
PARTICLE Particles[kParticlePoolSize]{};
char g_RenderPool_07c608a8[100 * 0x2f0]{};
void RenderDerivedState_Cancel() {}
void RenderDerivedState_Forget(const void*) {}
void RenderDerivedState_SaveFx(void*,std::size_t,bool) {}

static std::size_t allocations,requested;
void* operator new(std::size_t size) {
    ++allocations;
    requested+=size;
    if (auto p=std::malloc(size ? size : 1)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p,std::size_t) noexcept { std::free(p); }

static long ResidentKiB() {
    auto* file=std::fopen("/proc/self/statm","r");
    long pages=0;
    if (!file || std::fscanf(file,"%*d %ld",&pages)!=1) std::abort();
    std::fclose(file);
    return pages*sysconf(_SC_PAGESIZE)/1024;
}

constexpr int domains=int(RenderFxPool::Count);
constexpr int populations[][domains]={
    {}, {10,20,60,1,1,1,1}, {61,108,547,5,0,2,0},
    {200,712,2650,5,10,8,0}, {1000,2000,6000,5,10,100,100}
};

template<class Storage>
static std::size_t CheckTier(const Pool& p,const Storage& layer,
                             int& peak,int live) {
    // The old growth policy reached the next power of two, capped by the
    // physical slot count. Emptying the scene retained both layers until Reset.
    if (live>peak) {
        int n=1;
        while (n<live) n*=2;
        peak=std::min(n,p.count);
    }
    const std::size_t bytes=peak*p.bytes;
    assert(bytes==layer.capacity());
    if constexpr (std::is_same_v<Storage,std::vector<unsigned char>>)
        assert(bytes==layer.size());
    return bytes;
}

static bool Selected(int slot,int size,int pool,unsigned seed,int round,int stage,int count) {
    const unsigned offset=(seed+round*1789u+pool*53+stage*13)%size;
#ifdef FX_STORAGE_SCATTER
    constexpr int stride=73;
    assert(std::gcd(stride,size)==1);
#else
    constexpr int stride=1;
#endif
    return (slot*stride+offset)%size < unsigned(count);
}

#ifdef FX_STORAGE_GROWTH
// All identity fields stay constant. The marker varies with the physical
// slot and step, even across the old one-byte marker's 256-slot period.
static std::uint32_t Marker(int index,int round,int stage) {
    return (unsigned(round)<<20) | (unsigned(stage)<<16) | unsigned(index);
}
#endif

template<class Fn> static auto CaptureCost(Fn capture) {
    struct Result { std::size_t calls,bytes; double us; };
    allocations=requested=0;
    const auto start=std::clock();
    capture();
    return Result{allocations,requested,(std::clock()-start)*1.e6/CLOCKS_PER_SEC};
}

int main(int argc,char** argv) {
    if (argc==5 && std::strcmp(argv[4],"--metadata")==0) {
        // Force lazy construction without touching the payloads. Count
        // requested bytes separately from the static pool descriptors.
        allocations=requested=0;
        auto* pools=Pools();
        const auto calls=allocations, bytes=requested;
        for (int i=0;i<domains;++i) {
            assert(!pools[i].current.capacity() && !pools[i].previous.capacity());
        }
        allocations=requested=0;
        RenderFxSnapshots_Reset();
        assert(!allocations && !requested);
        std::puts("domains,pool_bytes,heap_calls,heap_bytes");
        std::printf("%d,%zu,%zu,%zu\n",domains,sizeof(Pool)*domains,calls,bytes);
        return 0;
    }
    const bool firstHistory=argc==5 && std::strcmp(argv[4],"--first-history")==0;
    const bool resetCost=argc==5 && std::strcmp(argv[4],"--reset-cost")==0;
    if (argc!=4 && !firstHistory && !resetCost) return 2;
    const int rounds=std::atoi(argv[1]),interval=std::atoi(argv[2]);
    const unsigned seed=std::strtoul(argv[3],nullptr,10);
    Tower::ready=true;
    RenderFxSnapshots_Reset();
    // Fault in the input arrays before timing any capture.
    for (int i=0;i<domains;++i) {
        auto& p=Pools()[i];
        assert(p.count==populations[4][i]);
        std::memset(p.base,0,p.count*p.bytes);
    }
    if (firstHistory)
        std::puts("round,live,history_bytes,begin_count,begin_bytes,begin_us,begin_minor_faults,rss_kib,peak_kib");
    else if (resetCost)
        std::puts("round,capture_count,capture_bytes,capture_us,retained_bytes,reset_us,rss_before_kib,rss_after_kib");
    else
        std::puts("round,stage,live,current_bytes,history_bytes,end_count,end_bytes,end_us,"
                  "end_minor_faults,begin_us,begin_count,begin_bytes,rss_kib,peak_kib"
#ifdef FX_STORAGE_GROWTH
                  ",begin_minor_faults"
#endif
                  );
    for (int r=0;r<rounds;++r) {
        if (!resetCost) RenderFxSnapshots_Reset();
        double captureUs=0;
        std::size_t captureCount=0,captureBytes=0,retained=0;
        int current[domains]{},previous[domains]{},last[domains]{};
        for (int i=0;i<domains;++i)
            assert(!Pools()[i].current.capacity() && !Pools()[i].previous.capacity());
        constexpr int steps[]={0,1,2,3,4,4,1,0,4,4,1,0};
        const int captures=firstHistory ? 2 : int(std::size(steps));
        int published=0;
        for (int j=0;j<captures;++j) {
            // Alternate an immediate burst with two progressive reloads.
            int bucket=r%3==0 && j==0 ? 4 : steps[j];
            // Rotate the initial publication across all non-empty populations.
            // Its first history capture precedes clearing the inputs on step two.
            if (firstHistory) bucket=j==0 ? 1+int((r+seed)%4) : 0;
            rusage b0{},b1{};
            bool sampleHistory=firstHistory;
#ifdef FX_STORAGE_GROWTH
            sampleHistory=true;
#endif
            if (sampleHistory && getrusage(RUSAGE_SELF,&b0)) return 2;
            const auto begin=CaptureCost(RenderFxSnapshots_BeginStep);
            if (sampleHistory && getrusage(RUSAGE_SELF,&b1)) return 2;
            int active=0;
            for (int k=0;k<domains;++k) {
                auto& p=Pools()[k];
                const int count=populations[bucket][k];
                active+=count;
                for (int i=0;i<p.count;++i) {
                    auto* s=p.base+i*p.bytes;
                    const bool live=Selected(i,p.count,k,seed,r,j,count);
                    if (live && !s[0]) RenderFxSnapshots_New(s);
                    s[0]=live;
#ifdef FX_STORAGE_GROWTH
                    const auto marker=Marker(i,r,j);
                    if (live) std::memcpy(s+p.bytes-sizeof marker,&marker,sizeof marker);
#else
                    if (live) s[p.bytes-1]=static_cast<unsigned char>(unsigned(r)+i+j);
#endif
                }
            }
            rusage before{},after{};
            if (getrusage(RUSAGE_SELF,&before)) return 2;
            const auto end=CaptureCost(RenderFxSnapshots_EndStep);
            if (getrusage(RUSAGE_SELF,&after)) return 2;
            std::size_t payload=0,history=0;
            for (int k=0;k<domains;++k) {
                auto& p=Pools()[k];
                payload+=CheckTier(p,p.current,current[k],populations[bucket][k]);
                history+=CheckTier(p,p.previous,previous[k],last[k]);
                for (int i=0;i<p.count;++i) {
                    auto* slot=p.base+i*p.bytes;
                    RenderFxView view;
                    const bool live=RenderFxSnapshots_Read(RenderFxPool(k),i,view);
                    assert(live==bool(*slot));
                    if (live) assert(view.current!=slot && !std::memcmp(view.current,slot,p.bytes));
#ifdef FX_STORAGE_GROWTH
                    if (!live) continue;
                    const bool paired=j && Selected(i,p.count,k,seed,r,j-1,last[k]);
                    assert(view.continuous==paired);
                    if (!paired) {
                        assert(view.previous==view.current);
                        continue;
                    }
                    const auto previous=Marker(i,r,j-1);
                    const auto prefix=p.bytes-sizeof previous;
                    assert(view.previous!=view.current && view.previous!=slot);
                    assert(!std::memcmp(view.previous,slot,prefix));
                    assert(!std::memcmp(view.previous+prefix,&previous,sizeof previous));
#endif
                }
                last[k]=populations[bucket][k];
            }
            if (resetCost) {
                captureUs+=begin.us+end.us;
                captureCount+=begin.calls+end.calls;
                captureBytes+=begin.bytes+end.bytes;
                retained=payload+history;
            } else if (firstHistory) {
                if (j==1 && std::printf("%d,%d,%zu,%zu,%zu,%.1f,%ld,%ld,%ld\n",
                        r,published,history,begin.calls,begin.bytes,begin.us,
                        b1.ru_minflt-b0.ru_minflt,ResidentKiB(),after.ru_maxrss)<0) return 2;
                published=active;
            } else {
                if (std::printf("%d,%d,%d,%zu,%zu,%zu,%zu,%.1f,%ld,%.1f,%zu,%zu,%ld,%ld",
                       r,j,active,payload,history,end.calls,end.bytes,end.us,
                       after.ru_minflt-before.ru_minflt,begin.us,begin.calls,begin.bytes,
                       ResidentKiB(),after.ru_maxrss)<0) return 2;
#ifdef FX_STORAGE_GROWTH
                if (std::printf(",%ld",b1.ru_minflt-b0.ru_minflt)<0) return 2;
#endif
                if (std::putchar('\n')==EOF) return 2;
            }
            if (std::fflush(stdout)) return 2;
            if (interval) std::this_thread::sleep_for(std::chrono::milliseconds(interval));
        }
        if (resetCost) {
            // The last frame is empty but both layers still retain their peak.
            // Account for the release separately from the next cold capture.
            const long before=ResidentKiB();
            const auto reset=CaptureCost(RenderFxSnapshots_Reset);
            const long after=ResidentKiB();
            assert(!reset.calls && !reset.bytes);
            for (int i=0;i<domains;++i)
                assert(!Pools()[i].current.capacity() && !Pools()[i].previous.capacity());
            if (std::printf("%d,%zu,%zu,%.1f,%zu,%.1f,%ld,%ld\n",r,captureCount,captureBytes,
                    captureUs,retained,reset.us,before,after)<0 || std::fflush(stdout)) return 2;
        }
    }
}
