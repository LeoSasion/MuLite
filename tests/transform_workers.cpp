// Delayed startup is injected by check_transform_workers.py. No game thread
// uses a test hook and the measured callbacks never wait while holding the
// team's mutex.
#include <array>
#include <atomic>
#include <cassert>
#include <cfenv>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <memory>
#include <mutex>
#include <thread>
#include <xmmintrin.h>

using namespace std::chrono_literals;
namespace Gate {
unsigned cores, delayed;
std::mutex mutex;
std::condition_variable changed;
void start(unsigned id)
{
    std::unique_lock<std::mutex> lock(mutex);
    assert(changed.wait_for(lock,5s,[&]{ return !(delayed & (1u<<id)); }));
}
void release()
{
    std::lock_guard<std::mutex> lock(mutex);
    delayed=0;
    changed.notify_all();
}
}

#include "team.h"

namespace {
const auto caller=std::this_thread::get_id();
struct Batch {
    std::atomic<bool> active{false};
    unsigned expected=0, arrived=0;
    int rounding;
    unsigned mxcsr;
    std::size_t size;
    std::array<std::atomic<int>,1025> visits;
    std::atomic<unsigned> helpers{0};
};

void visit(void* context, std::size_t begin, std::size_t end)
{
    auto& b=*static_cast<Batch*>(context);
    assert(b.active.load() && begin<=end && end<=b.size);
    assert(std::fegetround()==b.rounding && (_mm_getcsr() & ~63u)==b.mxcsr);
    const bool main=std::this_thread::get_id()==caller;
    if (b.expected) {
        std::unique_lock<std::mutex> lock(Gate::mutex);
        if (!main) {
            ++b.arrived;
            Gate::changed.notify_all();
        } else {
            assert(Gate::changed.wait_for(lock,5s,[&]{ return b.arrived==b.expected; }));
        }
    }
    if (!main) ++b.helpers;
    for (auto i=begin; i<end; ++i) assert(b.visits[i].fetch_add(1)==0);
    assert(b.active.load());
}

void exercise(unsigned helpers, unsigned delayed, int rounds)
{
    Gate::cores=helpers+1;
    Gate::delayed=delayed;
    unsigned available=helpers;
    for (unsigned i=0; i<helpers; ++i) available-=bool(delayed & (1u<<i));
    // Keep separate contexts alive until after the team has joined. Any
    // obsolete callback will check the closed flag before touching a range.
    auto jobs=std::make_unique<Batch[]>(rounds+4);
    TransformWorkers::Team team;
    assert(team.Workers()==helpers);
    for (int i=0; i<rounds+4; ++i) {
        auto& b=jobs[i];
        constexpr std::size_t sizes[]={0,1,2,3,7,17,400,1025};
        b.size=i<4 ? 401 : sizes[(i-4)%std::size(sizes)];
        b.rounding=i%2 ? FE_TONEAREST : FE_DOWNWARD;
        assert(!std::fesetround(b.rounding));
        _MM_SET_FLUSH_ZERO_MODE(i%3 ? _MM_FLUSH_ZERO_ON : _MM_FLUSH_ZERO_OFF);
        b.mxcsr=_mm_getcsr() & ~63u;
        if (i==3) Gate::release();
        // Force every unblocked helper to acquire a range on the first
        // three generations and all of them on the first released job.
        if (i<4) b.expected=i<3 ? available : helpers;
        for (std::size_t j=0; j<b.size; ++j) b.visits[j].store(0);
        b.active.store(true);
        team.Run(b.size,&b,visit);
        b.active.store(false);
        if (i<4) assert(b.helpers==b.expected);
        for (std::size_t j=0; j<b.size; ++j) assert(b.visits[j]==1);
    }
}
}

int main(int argc,char** argv)
{
    assert(argc==4);
    const int rounds=std::atoi(argv[1]), interval=std::atoi(argv[2]);
    const bool delayed=std::atoi(argv[3]);
    unsigned cases=0;
    for (unsigned helpers=0; helpers<=3; ++helpers) {
        for (unsigned mask=0; mask<(delayed ? 1u<<helpers : 1u); ++mask) {
            exercise(helpers,mask,rounds);
            ++cases;
            std::this_thread::sleep_for(std::chrono::milliseconds(interval));
        }
    }
    std::printf("PASS %u startup cases, %u batches, exact coverage and FP environment\n",
                cases,cases*(rounds+4));
}
