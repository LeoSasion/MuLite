// Deterministic timer and completed GPU queries drive the shipping profiler.
#include "render/RenderProfile.h"
#include "render/ProfileStats.h"
#include "render/BufferedDraw.h"
#include "rhi/GL/ProfileQueries.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
struct Clock : Platform::ITimer {
    unsigned now=0, reads=0;
    int64_t CounterFrequency() override { return 1000; }
    bool ReadCounter(int64_t& count) override { count=now; return true; }
    Platform::LocalDateTime LocalTime() override { return {}; }
    uint32_t Ticks() override { return now; }
    uint32_t MultimediaTicks() override { return now; }
    void SleepMilliseconds(uint32_t) override { assert(false); }
    Platform::TimerStart Start() override { ++reads; return {now,now}; }
    double Wait(const Platform::TimerStart& start,double minimum) override {
        assert(minimum==0);
        ++reads; return now-start.ticks;
    }
    void Shutdown() override {}
} timer;
std::string line;
int windows=0;
void expect(const char* field) {
    if (line.find(field)==std::string::npos) {
        std::fprintf(stderr,"Missing %s in %s\n",field,line.c_str());
        std::abort();
    }
}
}
namespace Platform { ITimer& GetTimer() { return timer; } }
namespace BufferedDraw { void Flush(const Vertex*) {} }
namespace RenderProfileGL {
void BeginFrame(int) {}
void SetPass(RenderProfile::Pass) {}
void EndFrame() {}
void Release() {}
std::uint64_t SkippedFrames() { return 0; }
std::uint64_t SkippedSegments() { return 0; }
bool Supported() { return true; }
}
extern "C" void DbgLogPublic(const char* text)
{
    if (std::string(text).find("PerfilR1 frame:")==0) { line=text; ++windows; }
}
int main()
{
    using namespace RenderProfile;
    { Frame off(true,4); }
    Toggle();
    { Frame loading(false,4); }
    assert(!timer.reads && !windows);
    // 97 frames of 19 ms, plus 50, 51 and 56 ms. Exactly 2 s.
    for (int i=0;i<100;++i) {
        Frame f(true,4);
        double times[PassCount]{100.-i};
        bool present[PassCount]{true};
        GpuResult(1,times,present); // late query from a different map
        GpuResult(4,times,present);
        timer.now+=i==3 ? 56 : i==25 ? 51 : i==50 ? 50 : 19;
    }
    assert(windows==1);
    expect("cuadros=100 "); expect("cpu_prom=20.000 ");
    expect("cpu_p50=19.000 "); expect("cpu_p95=19.000 ");
    expect("cpu_p99=51.000 "); expect("cpu_max=56.000 ");
    expect("cpu_mayor_50ms=2 "); expect("gpu_cuadros=100 ");
    expect("gpu_pasadas_p50=50.000 "); expect("gpu_pasadas_p95=95.000 ");
    expect("gpu_pasadas_p99=99.000");
    { Frame f(true,4); timer.now+=2000; }
    assert(windows==2);
    expect("cuadros=1 "); expect("gpu_cuadros=0 "); expect("gpu_pasadas_p99=0.000");
    expect("cpu_p50=2000.000 "); expect("cpu_p99=2000.000 "); expect("cpu_mayor_50ms=1 ");
    const std::vector<double> raw{9,4,1};
    assert(Summarize(raw).p50==4 && raw.front()==9);
    std::puts("PASS profile windows, P50/P95/P99, strict >50 ms, empty and foreign GPU samples");
}
