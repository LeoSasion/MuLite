// Keep the real Emscripten bridge and Dawn callback types. Drive only the
// asynchronous completion order and the presence of an acquired frame view.
#include <webgpu/webgpu.h>
#include <cassert>
#include <cstring>
#include <vector>
static std::vector<WGPUQueueWorkDoneCallbackInfo> pending;
static void capture(WGPUQueue, WGPUQueueWorkDoneCallbackInfo info) {
    assert(info.mode == WGPUCallbackMode_AllowSpontaneous && info.callback);
    pending.push_back(info);
}
#define wgpuQueueOnSubmittedWorkDone capture
#define wgpuTextureViewRelease(view) ((void)0)
#define wgpuInstanceProcessEvents(instance) ((void)0)
#include "rhi/WebGPU/Device.cpp"

static void present(bool world) {
    WebGPU::g.frameView = reinterpret_cast<WGPUTextureView>(&WebGPU::g);
    WebGPU::Present(world);
    assert(!WebGPU::FrameView() && WebGPU::g.framesInFlight == pending.size());
}
static void finish(unsigned index, WGPUQueueWorkDoneStatus status = WGPUQueueWorkDoneStatus_Success) {
    const auto done = pending.at(index);
    pending.erase(pending.begin() + index);
    done.callback(status, {}, done.userdata1, done.userdata2);
    assert(WebGPU::g.framesInFlight == pending.size());
}
static int events() { return EM_ASM_INT({ return Module['events']; }); }
static bool painted() { return EM_ASM_INT({ return !!Module['painted']; }); }

int main(int argc, char** argv) {
    EM_ASM({
        Module['events'] = 0;
        Module['writes'] = 0;
        Object.defineProperty(Module, 'painted', {
            set(value) { if (value === true) ++Module['writes']; },
            get() { return Module['writes'] !== 0; }
        });
        Module['worldFrame'] = complete => Module['events'] = Module['events'] * 10 + (complete ? 2 : 1);
        Module['onAbort'] = () => Module['events'] = Module['events'] * 10 + 3;
    });
    WebGPU::Present(true); // No frame view. A later submission must still qualify.
    assert(!events() && !painted() && pending.empty());
    if (argc > 1 && !std::strcmp(argv[1], "failed")) {
        present(true);
        finish(0, WGPUQueueWorkDoneStatus_Error);
        assert(events() == 13 && !painted());
    } else if (argc > 1 && !std::strcmp(argv[1], "reordered")) {
        present(true);
        present(true);
        finish(1);  // A different world frame completes first.
        assert(events() == 1 && painted());
        finish(0);
        assert(events() == 12);
    } else {
        present(false); // Loading page may complete when the scene has already changed.
        present(true);
        assert(events() == 1 && !painted());
        finish(0);
        assert(events() == 1 && painted());
        finish(0);
        assert(events() == 12);
        WebGPU::g = {}; // Recreate the device in the same module.
        for (int i = 0; i < 10000; ++i) { present(i != 0); finish(0); }
        assert(events() == 12 && painted());
        assert(EM_ASM_INT({ return Module['writes']; }) == 2);
        present(true);
        finish(0, WGPUQueueWorkDoneStatus_CallbackCancelled);
        assert(events() == 123);
    }
}
