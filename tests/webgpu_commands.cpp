// Exercise the shipping renderer and record its WebGPU boundary calls without
// an adapter. Resource handles are opaque IDs. No shader runs in this test.
#include "rhi/WebGPU/Renderer.cpp"
#include <cassert>
#include <cstdlib>
#include <ctime>
#include <new>
#ifdef SAMPLE_WEBGPU_RESETS
#include <chrono>
#include <thread>
#include <unistd.h>
#endif

namespace {
bool trace = false, available = true, mapped = false, payload = false;
#ifdef SAMPLE_WEBGPU_RESETS
size_t mockCalls=0, mockBytes=0, uploaded=0;
#endif
std::vector<unsigned char> staging;
#ifdef TEST_STAGING_FAILURES
// Only the explicit lifecycle test delays callbacks. Its frames all use
// the same staging size and never access two mapped ranges concurrently.
WGPUBuffer watching=nullptr;
int released=0;
bool denyRange=false, delayRemap=false;
std::vector<WGPUBufferMapCallbackInfo> callbacks;
std::vector<uint32_t> expectedRows;
unsigned tableCopies=0, tableWrites=0;
void FinishMap(size_t i,WGPUMapAsyncStatus status,bool deny=false) {
    assert(i<callbacks.size());
    const auto info=callbacks[i];
    callbacks.erase(callbacks.begin()+i);
    denyRange=deny;
    info.callback(status,{},info.userdata1,info.userdata2);
    denyRange=false;
}
#endif
size_t calls = 0, requested = 0;
unsigned nextId = 10, passes = 0, draws = 0;
template<class T> T Handle() { return reinterpret_cast<T>(uintptr_t(++nextId)); }
template<class... T> void Event(char op, T... values) {
    if (!trace) return;
    std::putchar(op);
    (std::printf(" %lld", (long long)values), ...);
    std::putchar('\n');
}
}

// Count operator new calls and requested bytes during warmed frames.
// This is allocation traffic, not the amount still live after ResetFrame.
void* operator new(size_t n) {
    ++calls;
    requested += n;
    if (void* p=std::malloc(n?n:1)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, size_t) noexcept { std::free(p); }

extern "C" void DbgLogPublic(const char*) {}
namespace WebGPU {
bool BeginFrame() { return available; }
unsigned Width() { return 640; }
unsigned Height() { return 480; }
WGPUDevice GetDevice() { return nullptr; }
WGPUQueue GetQueue() { return nullptr; }
WGPUTextureFormat SurfaceFormat() { return WGPUTextureFormat_RGBA8Unorm; }
WGPUTexture FrameTexture() { return reinterpret_cast<WGPUTexture>(1); }
WGPUTextureView FrameView() { return reinterpret_cast<WGPUTextureView>(2); }
}
namespace Gfx {
int Multisample() { return 1; }
bool TextureBicubic() { return false; }
bool TextureMipmaps() { return false; }
}
namespace RenderState {
Fixed& Mutable() { static Fixed state; return state; }
const Fixed& Get() { return Mutable(); }
uint64_t revision=0;
uint64_t MatrixRevision() { return 0; }
uint64_t MaterialRevision() { return revision; }
const float* Top(Gfx::Matrix) { static float m[16]{}; return m; }
const float* ModelViewProjection() { return Top(Gfx::Matrix::ModelView); }
}
namespace BufferedDraw { void Flush(const Vertex*) {} }
namespace Skinning::Pose {
const Mesh* Find(const void*,const void*,const float*,int) { static Mesh mesh; return &mesh; }
bool LightMatches(const Mesh&,const float*,int,const float*) { return true; }
const std::vector<float>& Palette() { static std::vector<float> p(12); return p; }
unsigned long long Revision() { return 1; }
float RotationScale() { return 1; }
float BodyScale() { return 1; }
const float* Origin() { static float v[3]{}; return v; }
const float* Direction() { return Origin(); }
const float* Coefficients() { return Origin(); }
}
namespace MeshTopology {
std::vector<Skinning::StaticVertex> UploadVertices(const Mesh&,const MeshDraw::Input&) { return std::vector<Skinning::StaticVertex>(3); }
}

#define RESOURCE(Name) \
WGPU##Name wgpuDeviceCreate##Name(WGPUDevice, const WGPU##Name##Descriptor*) { return Handle<WGPU##Name>(); }
RESOURCE(BindGroup)
RESOURCE(BindGroupLayout)
RESOURCE(PipelineLayout)
RESOURCE(RenderPipeline)
RESOURCE(Texture)
RESOURCE(CommandEncoder)
RESOURCE(Sampler)
RESOURCE(ShaderModule)
#undef RESOURCE
#define RELEASE(Name) void wgpu##Name##Release(WGPU##Name) {}
RELEASE(BindGroup)
RELEASE(BindGroupLayout)
RELEASE(PipelineLayout)
RELEASE(RenderPipeline)
RELEASE(Texture)
RELEASE(TextureView)
#ifdef TEST_STAGING_FAILURES
void wgpuBufferRelease(WGPUBuffer b) { if (b==watching) ++released; }
#else
RELEASE(Buffer)
#endif
RELEASE(CommandBuffer)
RELEASE(CommandEncoder)
RELEASE(RenderPassEncoder)
RELEASE(ShaderModule)
RELEASE(Sampler)
#undef RELEASE

WGPUTextureView wgpuTextureCreateView(WGPUTexture,const WGPUTextureViewDescriptor*) { return Handle<WGPUTextureView>(); }
WGPUBuffer wgpuDeviceCreateBuffer(WGPUDevice,const WGPUBufferDescriptor* d) {
    if (d->mappedAtCreation) {
        if (!mapped) return nullptr;
        // A real device supplies its own mapped memory. Keep the surrogate
        // backing vector visible in totals but report its cost separately.
#ifdef SAMPLE_WEBGPU_RESETS
        const size_t priorCalls=calls, priorBytes=requested;
#endif
        staging.resize(d->size);
#ifdef SAMPLE_WEBGPU_RESETS
        mockCalls+=calls-priorCalls;
        mockBytes+=requested-priorBytes;
#endif
    }
    Event('B',d->size,d->usage);
    return Handle<WGPUBuffer>();
}
void* wgpuBufferGetMappedRange(WGPUBuffer,size_t offset,size_t size) {
#ifdef TEST_STAGING_FAILURES
    if (denyRange) return nullptr;
#endif
    assert(offset+size<=staging.size());
    return staging.data()+offset;
}
WGPUFuture wgpuBufferMapAsync(WGPUBuffer,WGPUMapMode,size_t,size_t,WGPUBufferMapCallbackInfo info) {
#ifdef TEST_STAGING_FAILURES
    if (delayRemap) { callbacks.push_back(info); return {}; }
#endif
    info.callback(WGPUMapAsyncStatus_Success,{},info.userdata1,info.userdata2);
    return {};
}
void wgpuBufferUnmap(WGPUBuffer) {}
void wgpuQueueWriteBuffer(WGPUQueue,WGPUBuffer b,uint64_t offset,const void* data,size_t n) {
    Event('U',b,offset,n);
#ifdef TEST_STAGING_FAILURES
    if (b && b==WebGPU::g.drawBuffer && !expectedRows.empty()) {
        assert(!offset && n==expectedRows.size()*sizeof(uint32_t));
        assert(!std::memcmp(data,expectedRows.data(),n));
        ++tableWrites;
    }
#endif
#ifdef SAMPLE_WEBGPU_RESETS
    uploaded+=n;
#endif
    if (payload) {
        // Emscripten's default terminal interprets NULs and non-UTF8 bytes.
        constexpr char hex[]="0123456789abcdef";
        const auto* raw=static_cast<const unsigned char*>(data);
        for (size_t i=0;i<n;++i) {
            std::putchar(hex[raw[i]>>4]);
            std::putchar(hex[raw[i]&15]);
            if (i%64==63 || i+1==n) std::putchar('\n');
        }
    }
    if (trace && b && b==WebGPU::g.drawBuffer) {
        assert(n%8==0);
        const auto* bytes=static_cast<const unsigned char*>(data);
        for (size_t i=0;i<n;i+=8) {
            uint32_t row[2];
            std::memcpy(row,bytes+i,sizeof(row));
            Event('T',i/8,row[0],row[1]);
        }
    }
}
void wgpuCommandEncoderCopyBufferToBuffer(WGPUCommandEncoder,WGPUBuffer,uint64_t at,WGPUBuffer dest,uint64_t offset,uint64_t n) {
    assert(at+n<=staging.size());
    Event('M',at);
#ifdef TEST_STAGING_FAILURES
    if (dest && dest==WebGPU::g.drawBuffer) ++tableCopies;
#endif
    wgpuQueueWriteBuffer(nullptr,dest,offset,staging.data()+at,n);
}
void wgpuCommandEncoderCopyTextureToTexture(WGPUCommandEncoder,const WGPUTexelCopyTextureInfo*,const WGPUTexelCopyTextureInfo*,const WGPUExtent3D*) { Event('C'); }
void wgpuQueueSubmit(WGPUQueue,size_t n,const WGPUCommandBuffer*) { Event('S',n); }
WGPUCommandBuffer wgpuCommandEncoderFinish(WGPUCommandEncoder,const WGPUCommandBufferDescriptor*) { return Handle<WGPUCommandBuffer>(); }
WGPURenderPassEncoder wgpuCommandEncoderBeginRenderPass(WGPUCommandEncoder,const WGPURenderPassDescriptor* d) {
    ++passes;
    Event('P',passes,d->colorAttachmentCount,d->colorAttachmentCount?int(d->colorAttachments[0].loadOp):-1,
          d->depthStencilAttachment?int(d->depthStencilAttachment->depthLoadOp):-1);
    return Handle<WGPURenderPassEncoder>();
}
void wgpuRenderPassEncoderSetViewport(WGPURenderPassEncoder,float x,float y,float w,float h,float,float) { Event('V',x,y,w,h); }
void wgpuRenderPassEncoderSetBindGroup(WGPURenderPassEncoder,uint32_t i,WGPUBindGroup group,size_t,const uint32_t*) { Event('G',i,group); }
void wgpuRenderPassEncoderSetPipeline(WGPURenderPassEncoder,WGPURenderPipeline pipeline) { Event('L',pipeline); }
void wgpuRenderPassEncoderSetIndexBuffer(WGPURenderPassEncoder,WGPUBuffer b,WGPUIndexFormat,uint64_t,uint64_t) { Event('I',b); }
void wgpuRenderPassEncoderSetVertexBuffer(WGPURenderPassEncoder,uint32_t,WGPUBuffer b,uint64_t,uint64_t) { Event('A',b); }
void wgpuRenderPassEncoderDraw(WGPURenderPassEncoder,uint32_t n,uint32_t instances,uint32_t first,uint32_t id) {
    ++draws; Event('D',n,instances,first,id);
}
void wgpuRenderPassEncoderDrawIndexed(WGPURenderPassEncoder,uint32_t n,uint32_t instances,uint32_t first,int32_t base,uint32_t id) {
    ++draws; Event('Q',n,instances,first,base,id);
}
void wgpuRenderPassEncoderEnd(WGPURenderPassEncoder) { Event('E'); }

namespace {
void Submit(unsigned mode, int count) {
    static BufferedDraw::Vertex v[8]{};
    BufferedDraw::WGPU::Submit(mode,v,count);
}
void SubmitMesh() {
    static MeshTopology::Mesh mesh;
    if (mesh.indices.empty()) {
        mesh.indices={0,1,2};
        mesh.revision=mesh.residentRevision=1;
    }
    MeshDraw::Input in{};
    Skinning::ResidentDraw draw{};
    in.key=draw.key=&mesh;
    draw.indices=mesh.indices.size();
    if (!WebGPU::DrawResidentMesh(in,mesh,draw)) std::abort();
}
void Record(int count,int batch,bool shadow) {
    using namespace WebGPU;
    g.shadowFrame=g.shadowScene=shadow;
    g.shadowCasting=true;
    for (int i=0;i<count;++i) {
        if (i%batch==0) GfxDevice::WGPU::Clear(Gfx::ClearDepthBuffer);
        if (i%17==0) ++RenderState::revision;
        if (i%11==0) SubmitMesh();
        else if (i%5==0) Submit(TriangleStrip,4);
        else if (i%3==0) Submit(Triangles,3);
        else Submit(Quads,4);
    }
}
void Frame(int count,int batch,bool shadow) {
    Record(count,batch,shadow);
    WebGPU::EncodePasses();
}

// Each write includes its contents in addition to the original command trace.
// Exercise holes in both shadow and viewport traversal, and both upload paths.
void Payload() {
    using namespace WebGPU;
    payload=trace=true;
    BufferedDraw::Vertex vertices[4]{};
    for (int i=0;i<4;++i) {
        vertices[i].position[0]=float(i+1);
        vertices[i].color[1]=0.25f*i;
        vertices[i].uv[0]=float(-i);
    }
    for (bool useMapping:{false,true}) {
        mapped=useMapping;
        g.shadowFrame=g.shadowScene=g.shadowCasting=true;
        SubmitMesh();
        Submit(Lines,2); // not a caster
        ++RenderState::revision;
        GfxDevice::WGPU::Clear(Gfx::ClearDepthBuffer);
        const int x=RenderState::Mutable().viewport[0];
        RenderState::Mutable().viewport[0]=700;
        Submit(Quads,4); // clipped in the color pass only
        RenderState::Mutable().viewport[0]=x;
        BufferedDraw::WGPU::Submit(Quads,vertices,4);
        SubmitMesh();
        const unsigned before=draws;
        EncodePasses();
        assert(draws==before+8);
        Frame(512,23,true);
        Frame(1,1,false);
    }
}
#ifdef TEST_STAGING_FAILURES
void StagingLifecycle() {
    using namespace WebGPU;
    mapped=delayRemap=true;
    denyRange=true;
    Frame(32,12,true);
    assert(g.staging.empty() && callbacks.empty() && draws==56);
    // All draw storage is now warm. Neither a null range nor a rejected
    // buffer should allocate per-frame callback state for the direct write.
    calls=requested=0;
    Frame(32,12,true);
    assert(!calls && !requested && draws==112);
    mapped=denyRange=false;
    Frame(32,12,true);
    assert(!calls && !requested && draws==168 && g.staging.empty());
    mapped=true;
    for (int i=0;i<64;++i) {
        Frame(32,12,true);
        assert(callbacks.size()==1 && g.staging.size()==1);
        watching=g.staging[0]->buffer;
        released=0;
        // A completed callback owns no future opportunity to reclaim this
        // record, even when success is followed by a null mapped range.
        FinishMap(0,WGPUMapAsyncStatus_Success,true);
        assert(g.staging.empty() && released==1);
    }
    Frame(32,12,true);
    Frame(32,12,true);
    assert(g.staging.size()==2 && callbacks.size()==2);
    watching=g.staging[0]->buffer;
    released=0;
    const auto survivor=g.staging[1]->buffer;
    FinishMap(1,WGPUMapAsyncStatus_Success);
    FinishMap(0,WGPUMapAsyncStatus_Error);
    assert(released==1 && g.staging.size()==1 && g.staging[0]->buffer==survivor);
    Frame(32,12,true);
    assert(g.staging.size()==1 && g.staging[0]->buffer==survivor && callbacks.size()==1);
    // Keep the small mapping in flight. Reject the next buffer, grow
    // the fallback table and then check that its tail is never uploaded.
    auto checkTable=[](int n,bool expectMapping) {
        Record(n,193,true);
        for (const auto& draw : g.draws) {
            expectedRows.push_back(uint32_t(draw.uniformOffset/UniformStride));
            expectedRows.push_back(uint32_t(draw.skinOffset/UniformStride));
        }
        tableCopies=tableWrites=0;
        EncodePasses();
        assert(tableWrites==1 && tableCopies==unsigned(expectMapping));
        expectedRows.clear();
        assert(g.staging.size()==1 && callbacks.size()==1);
    };
    mapped=false;
    checkTable(8192,false);
    checkTable(1,false);
    FinishMap(0,WGPUMapAsyncStatus_Success);
    mapped=true;
    checkTable(51,true);
    assert(g.staging[0]->buffer==survivor);
    watching=survivor;
    released=0;
    ReleaseObjects();
    assert(g.staging.empty() && released==1);
    FinishMap(0,WGPUMapAsyncStatus_Aborted);
    assert(callbacks.empty() && released==1);
    std::puts("PASS initial range failure, 64 null remaps, reordering, fallback table growth, reuse and shutdown");
}
#endif
#ifdef SAMPLE_WEBGPU_RESETS
int SampleResets(int cycles,int delay,bool breakdown,bool direct) {
    using namespace WebGPU;
    mapped=!direct;
    std::printf("step,submitted,available,shadow,draws,allocations,allocated_bytes,command_capacity,"
                "capacity_bytes,rss_kib,cpu_us,wall_us,elapsed_s,process_cpu_s");
    if (breakdown) std::printf(",record_us,encode_us,renderer_calls,renderer_bytes,mock_calls,mock_bytes,"
                               "uploaded_bytes,table_capacity_bytes");
    std::putchar('\n');
    using Clock=std::chrono::steady_clock;
    const auto start=Clock::now();
    const long page=sysconf(_SC_PAGESIZE);
    if (page<=0 || cycles<=0 || delay<0) return 2;
    for (int i=0;i<cycles;++i) {
        // Sleep after each sample. A late frame must not create catch-up work.
        if (i && delay) std::this_thread::sleep_for(std::chrono::milliseconds(delay));
        // Mix empty, small and large frames with occasional rejected submissions.
        constexpr int normal[]={32,512,4096,1,0,93,512,4096,32,8,2048,4096,136,800,1,193};
        const int n=i%128==16?16384:normal[i%std::size(normal)];
        const bool shadow=i%3!=0;
        available=i%37!=7;
        const auto wall=Clock::now();
        const auto cpu=std::clock();
        calls=requested=draws=0;
        mockCalls=mockBytes=uploaded=0;
        Record(n,193,shadow);
        const auto split=breakdown ? std::clock() : cpu;
        EncodePasses();
        const auto done=std::clock();
        const double used=1e6*(done-cpu)/CLOCKS_PER_SEC;
        const auto micros=std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-wall).count();
        assert(g.passes.empty() && g.draws.empty() && g.vertices.empty() && g.skins.empty());
        assert((draws>0)==(available && n>0));
        const size_t kept=g.draws.capacity();
        auto* stat=std::fopen("/proc/self/statm","r");
        long total=0,rss=0;
        if (!stat) return 2;
        const int fields=std::fscanf(stat,"%ld %ld",&total,&rss);
        if (std::fclose(stat) || fields!=2) return 2;
        std::printf("%d,%d,%d,%d,%u,%zu,%zu,%zu,%zu,%ld,%.1f,%lld,%.3f,%.6f",i,n,available,shadow,draws,
                    calls,requested,kept,kept*sizeof(Draw),rss*page/1024,used,(long long)micros,
                    std::chrono::duration<double>(Clock::now()-start).count(),double(std::clock())/CLOCKS_PER_SEC);
        if (breakdown) {
            assert(!direct || (!mockCalls && !mockBytes));
            std::printf(",%.1f,%.1f,%zu,%zu,%zu,%zu,%zu,%zu",
                        1e6*(split-cpu)/CLOCKS_PER_SEC,1e6*(done-split)/CLOCKS_PER_SEC,
                        calls-mockCalls,requested-mockBytes,mockCalls,mockBytes,uploaded,
                        g.drawTable.capacity()*sizeof(uint32_t));
        }
        std::putchar('\n');
        if (std::fflush(stdout)) return 2;
    }
    return 0;
}
#endif
}
int main(int argc,char** argv) {
    using namespace WebGPU;
    g.ready=true;
    GfxDevice::WGPU::Reset();
    RenderState::Mutable().caps[RenderState::CapIndex(Gfx::Cap::DepthTest)]=true;
#ifdef SAMPLE_WEBGPU_RESETS
    if (argc==3 || argc==4)
        return SampleResets(std::atoi(argv[1]),std::atoi(argv[2]),argc==4,argc==4 && !std::strcmp(argv[3],"direct"));
#endif
#ifdef TEST_STAGING_FAILURES
    if (argc==2 && !std::strcmp(argv[1],"staging")) { StagingLifecycle(); return 0; }
#endif
    if (argc==2 && !std::strcmp(argv[1],"payload")) { Payload(); return 0; }
    if (argc>1) {
        mapped=true;
        for (int n:{32,512,4096}) {
            const int reps= n==32?400:n==512?50:8;
            for (int j=0;j<3;++j) Frame(n,193,true);
            calls=requested=draws=0;
            const auto start=std::clock();
            for (int j=0;j<reps;++j) Frame(n,193,true);
            const double us=1e6*(std::clock()-start)/CLOCKS_PER_SEC/reps;
            std::printf("%d %u %zu %zu %.3f\n",n,draws/reps,calls/reps,requested/reps,us);
        }
        return 0;
    }
    trace=true;
    EncodePasses();
    assert(passes==0);
    GfxDevice::WGPU::Clear(Gfx::ClearColorBuffer);
    GfxDevice::WGPU::Clear(Gfx::ClearDepthBuffer);
    EncodePasses();
    assert(passes==1 && !draws);
    available=false;
    Frame(19,5,true);
    assert(passes==1 && !draws);
    available=true;
    Submit(Quads,4); Submit(Quads,4);
    GfxDevice::WGPU::Clear(Gfx::ClearDepthBuffer);
    Submit(Quads,4);
    EncodePasses();
    assert(passes==3 && draws==2);
    // Switch from direct queue writes to mapped staging with immediate
    // remap callbacks. No asynchronous device behavior is modeled.
    mapped=true;
    Frame(93,13,true);
    Submit(TriangleStrip,4); Submit(TriangleStrip,4);
    Submit(LineLoop,3); Submit(LineStrip,3);
    GfxDevice::WGPU::PostProcess(true,0);
    GfxDevice::WGPU::Clear(Gfx::ClearColorBuffer);
    // Skipping a clipped draw must not shift the following draw ID.
    RenderState::Mutable().viewport[0]=700;
    Submit(Quads,4);
    GfxDevice::WGPU::Reset();
    SubmitMesh();
    g.passes.emplace_back().atmosphere=true;
    Submit(Points,1);
    EncodePasses();
    // A merged run bigger than the default quad index buffer.
    for (int i=0;i<4101;++i) Submit(Quads,4);
    EncodePasses();
    assert(g.indexQuads>=4101);
    Frame(5,2,false);
    Frame(4096,193,true);
    Frame(1,1,false);
    assert(g.passes.empty());
    assert(passes==45 && draws==7112);
    std::printf("PASS %u passes %u draws\n",passes,draws);
}
