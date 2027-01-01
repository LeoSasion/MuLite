// Exercise the real GL mesh, palette, material and immediate-mode paths.
// Only shadow capture, profiling and backend selection are stubbed.
#include "platform/GL/glad.h"
#include "gl_context.h"
#include "rhi/Api.h"
#include "render/RenderState.h"
#include "render/model/MeshTopology.h"
#include "rhi/GL/ShadowMap.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstring>
#include <ctime>
#include <vector>

extern "C" void DbgLogPublic(const char* text) { std::fprintf(stderr,"%s\n",text); }
namespace RenderProfile {
bool active=true;
std::uint64_t bytes=0,draws=0;
void BufferUpload(std::uint64_t n,std::uint64_t) { bytes+=n; }
void CountDraw(std::uint64_t,std::uint64_t) { ++draws; }
}
namespace RenderProfileGL {
void ObserveProgram(unsigned) {}
void ObserveTexture(unsigned,unsigned) {}
}
namespace Gfx {
void ResetState() { RenderState::Reset(); }
bool TextureBicubic() { return false; }
bool TextureMipmaps() { return false; }
}
namespace ShadowMapGL {
bool Capturing() { return false; }
void Capture(const CasterVertex*,std::size_t) { std::abort(); }
void CaptureMesh(const MeshTopology::Mesh&,const MeshDraw::Input&) { std::abort(); }
void CaptureImmediate(unsigned,const BufferedDraw::Vertex*,std::size_t) { std::abort(); }
}
#define FORWARD(ret,name,params,args) ret name params { return GL::name args; }
namespace Skinning { MU_SKINNING_API(FORWARD) }
namespace BufferedDraw::Backend { MU_BUFFERED_DRAW_API(FORWARD) }
#undef FORWARD

static void texture() {
    GLuint tex;
    glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);
    std::array<unsigned char,16*16*4> data;
    for(std::size_t i=0;i<data.size();++i) data[i]=30+(i*71+i/7)%223;
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,16,16,0,GL_RGBA,GL_UNSIGNED_BYTE,data.data());
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    auto& s=RenderState::Mutable();
    s.caps[RenderState::CapIndex(Gfx::Cap::Texture2D)]=true;
    RenderState::TouchMaterial();
    RenderState::SetMatrixMode(Gfx::Matrix::Texture);
    const float m[]{.93f,.17f,0,.1f, -.08f,1.05f,0,0, .05f,.2f,1,0, .014f,-.041f,0,1};
    RenderState::LoadMatrix(m);
    glViewport(0,0,size,size);
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
}

struct Fixture {
    struct Raw { short bone,pad;float p[3]; };
    struct Normal { Raw vertex;float unused; };
    static_assert(sizeof(Raw)==16 && sizeof(Normal)==20);
    static constexpr int capacity=1025;
    std::array<Raw,capacity> raw{},alternate{};
    std::array<Normal,capacity> normals{};
    std::array<float,capacity*3> world{},colors{};
    std::array<float,capacity*2> uv{},chrome{};
    std::array<float,capacity> light{};
    std::array<short,9*capacity> faces{};
    float tint[3]{.47f,.82f,1.27f};
    float bones[24]{1,0,0,.125f, 0,1,0,0, 0,0,1,.125f,
                    .96f,.26f,0,0, -.26f,.96f,0,.09f, 0,0,1,0};
    MeshDraw::Input mesh{};

    explicit Fixture(int n) {
        for(int i=0;i<=n;++i) {
            float a=i*6.283185f/n, r=i?.67f:0.f;
            raw[i]={short(i&1),0,{r*std::cos(a),r*std::sin(a),.15f}};
            normals[i].vertex={short(i&1),0,{.05f,.1f,1.f}};
            alternate[i]=raw[i];alternate[i].p[0]-=.2f;
            std::copy_n(raw[i].p,3,world.data()+3*i);
            light[i]=.75f;
            for(int j=0;j<3;++j) colors[i*3+j]=light[i]*tint[j];
            uv[2*i]=r*std::cos(a)+.3f;uv[2*i+1]=r*std::sin(a)+.5f;
            chrome[2*i]=std::sin(a)-.17f;chrome[2*i+1]=std::cos(a)*.86f;
        }
        for(int f=0;f<n;++f) {
            const short v[]={0,short(f+1),short((f+1)%n+1)};
            for(int k=0;k<3;++k) {
                faces[f*9+k]=v[k];
                faces[f*9+3+k]=(v[k]+(k==0 ? f%3 : 0))%(n+1);
                faces[f*9+6+k]=(v[k]*3+1)%(n+1);
            }
        }
        mesh.key=faces.data();mesh.model=this;
        mesh.faces=reinterpret_cast<const unsigned char*>(faces.data());
        mesh.faceCount=n;mesh.positionCount=mesh.normalCount=mesh.uvCount=n+1;
        mesh.uv=uv.data();mesh.chromeUV=chrome.data();mesh.positions=world.data();mesh.colors=colors.data();
        mesh.bodyLight=tint;mesh.light=true;mesh.offset=true;mesh.u=.125f;mesh.v=-.08f;
        mesh.rawVertices=reinterpret_cast<const unsigned char*>(raw.data());
        mesh.rawNormals=reinterpret_cast<const unsigned char*>(normals.data());
    }

    void capture(int count=2,const Raw* source=nullptr) {
        const float origin[]{-.06f,.045f,0},dir[]{0,0,1},coeff[]{.8f,.4f,.2f};
        const Skinning::Source src{mesh.key,source?reinterpret_cast<const unsigned char*>(source):mesh.rawVertices,
            mesh.rawNormals,world.data(),light.data(),mesh.positionCount,mesh.normalCount};
        Skinning::Capture(this,bones,count,1.04f,.94f,origin,dir,coeff,&src,1);
    }

    void draw(int mode,float alpha=.72f) {
        mesh.mode=mode;mesh.alpha=alpha;
        assert(MeshDraw::GL::Draw(mesh));
        if(mode==4) {
            const auto last=faces[9*mesh.faceCount-4];
            const auto v=BufferedDraw::CaptureAttributes();
            assert(!std::memcmp(v.color,tint,3*sizeof(float)) && v.color[3]==std::min(alpha,1.f));
            assert(!std::memcmp(v.uv,chrome.data()+last*2,2*sizeof(float)) && v.uv[2]==0 && v.uv[3]==1);
        }
    }
};

static void frame(std::FILE* output) {
    BufferedDraw::Flush();
    std::array<unsigned char,size*size*4> pixels{};
    glReadPixels(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
    assert(glGetError()==GL_NO_ERROR);
    assert(std::count_if(pixels.begin(),pixels.end(),[](auto v){return v!=0;})>400);
    const auto v=BufferedDraw::CaptureAttributes();
    assert(std::fwrite(&v,sizeof(v),1,output)==1);
    assert(std::fwrite(pixels.data(),pixels.size(),1,output)==1);
    glClear(GL_COLOR_BUFFER_BIT);
}

static void gui() {
    BufferedDraw::Begin(BufferedDraw::Primitive::Quads);
    // Deliberately inherit the preceding mesh's current color and UV.
    BufferedDraw::Vertex2f(-.95f,.4f);BufferedDraw::Vertex2f(-.4f,.4f);
    BufferedDraw::Vertex2f(-.4f,.9f);BufferedDraw::Vertex2f(-.95f,.9f);
    BufferedDraw::End();
}

static void replay(std::FILE* out,int n) {
    Fixture f(n),g(n+1);
    glClear(GL_COLOR_BUFFER_BIT);
    f.capture();f.draw(4);frame(out); // cold
    f.draw(2);frame(out); // warm resident mesh
    const auto bytes=RenderProfile::bytes;
    f.draw(4);frame(out);
    const auto corners=MeshTopology::Get(f.mesh)->corners.size();
    std::printf("warm %zu %llu\n",corners,(unsigned long long)(RenderProfile::bytes-bytes));
    for(int i=0;i<6;++i) {
        gui(); // pending before changing layouts
        f.tint[0]=.15f+i*.135f;
        for(auto& u:f.chrome) u+=.063f;
        f.bones[3]-=.04f;f.capture();
        f.draw(4,.25f*i+.08f);gui();f.draw(i%2?2:1);f.draw(4);gui();frame(out);
    }
    g.capture();g.draw(1);g.draw(4);frame(out);
    f.capture();f.draw(4);frame(out);
    f.world[0]+=.57f;f.draw(4);frame(out); // CPU deformation
    f.world[0]=0;f.draw(4);frame(out);
    f.capture(1);f.draw(4);frame(out); // palette too short
    f.capture(2,f.alternate.data());f.draw(4);frame(out); // source changed
    f.mesh.rawVertices=reinterpret_cast<const unsigned char*>(f.alternate.data());
    f.draw(2);f.draw(4);frame(out);
    MeshDraw::GL::ToggleResident();f.draw(4);frame(out);
    MeshDraw::GL::ToggleResident();f.draw(4);frame(out);
    Skinning::Invalidate();f.draw(4);frame(out);
    f.capture();MeshTopology::Forget(f.mesh.key);f.draw(4);f.draw(2);f.draw(4);frame(out);
    MeshDraw::GL::Release();f.draw(2);f.draw(4);frame(out);
    MeshDraw::GL::Release();Skinning::Invalidate();
}

// Keep real GL names seen in each context, then verify their destruction.
static PFNGLGENBUFFERSPROC genBuffers;
static PFNGLGENVERTEXARRAYSPROC genArrays;
static std::vector<GLuint> buffers,arrays;
static void stress() {
    std::size_t allBuffers=0,allArrays=0;
    for(int round=0;round<4;++round) {
        Context ctx(24);
        genBuffers=glad_glGenBuffers;
        genArrays=glad_glGenVertexArrays;
        glad_glGenBuffers=[](GLsizei n,GLuint* names) {
            genBuffers(n,names);buffers.insert(buffers.end(),names,names+n);
        };
        glad_glGenVertexArrays=[](GLsizei n,GLuint* names) {
            genArrays(n,names);arrays.insert(arrays.end(),names,names+n);
        };
        assert(BufferedDraw::Initialize());
        texture();
        GLuint sentinelTexture,sentinelBuffer;
        glGenTextures(1,&sentinelTexture);
        genBuffers(1,&sentinelBuffer);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_BUFFER,sentinelTexture);
        glBindBuffer(GL_TEXTURE_BUFFER,sentinelBuffer);
        glActiveTexture(GL_TEXTURE0);
        for(int block=0;block<4;++block) {
            Fixture f(90);
            for(int i=0;i<96;++i) {
                MeshTopology::Forget(f.mesh.key);
                f.raw[0].p[0]=float(i%13)*.01f;
                f.faces[0]=(i%3==0)?2:0;
                f.capture();f.draw(2);
                for(int j=0;j<6;++j) {
                    f.chrome[0]-=.015f;f.bones[3]-=.002f;
                    auto divisor=glad_glVertexAttribDivisor;
                    const auto before=RenderProfile::bytes;
                    if(!i && !j) glad_glVertexAttribDivisor=nullptr;
                    f.capture();f.draw(4);
                    glad_glVertexAttribDivisor=divisor;
                    if(!i && !j)
                        assert(RenderProfile::bytes-before>=64*MeshTopology::Get(f.mesh)->corners.size());
                }
                f.bones[3]=.125f;
                f.world[1]=.4f;f.draw(4);f.world[1]=0.f;f.draw(4);
                if((i%8)==0) { gui();BufferedDraw::Suspend(); }
                assert(glGetError()==GL_NO_ERROR);
            }
            MeshDraw::GL::Release();Skinning::Invalidate();
            GLint active,buffer,tex;
            glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
            glGetIntegerv(GL_TEXTURE_BUFFER,&buffer);
            glActiveTexture(GL_TEXTURE1);glGetIntegerv(GL_TEXTURE_BINDING_BUFFER,&tex);
            assert(active==GL_TEXTURE0 && GLuint(buffer)==sentinelBuffer && GLuint(tex)==sentinelTexture);
            glActiveTexture(GL_TEXTURE0);
        }
        glDeleteBuffers(1,&sentinelBuffer);glDeleteTextures(1,&sentinelTexture);
        BufferedDraw::Release();glFinish();
        for(auto name:buffers) assert(!glIsBuffer(name));
        for(auto name:arrays) assert(!glIsVertexArray(name));
        assert(glGetError()==GL_NO_ERROR);
        allBuffers+=buffers.size();allArrays+=arrays.size();
        buffers.clear();arrays.clear();
    }
    std::printf("4 contexts, %llu draws, %zu buffers and %zu VAOs retired\n",
                (unsigned long long)RenderProfile::draws,allBuffers,allArrays);
}

static void benchmark(bool rasterize) {
    if (!rasterize) glEnable(GL_RASTERIZER_DISCARD);
    int n;
    std::puts("ready");std::fflush(stdout);
    while(std::scanf("%d",&n)==1) {
        assert(n>=4 && n<Fixture::capacity);
        Fixture f(n);
        f.capture();f.draw(2);
        for(int i=0;i<10;++i) f.draw(4);
        glFinish();
        const int loops=rasterize?24:std::min(550,16000/n);
        auto cpu=[]() {
            timespec ts;
            assert(clock_gettime(CLOCK_THREAD_CPUTIME_ID,&ts)==0);
            return ts.tv_sec*1e9+ts.tv_nsec;
        };
        const auto cpu0=cpu();
        const auto begin=std::chrono::steady_clock::now();
        for(int i=0;i<loops;++i) {
            f.chrome[i%n]+=1e-3f;
            f.draw(4,.5f+(i%3)*.16f);
        }
        glFinish();
        const auto ns=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-begin).count()/loops;
        std::printf("%.3f %.3f\n",ns,(cpu()-cpu0)/loops);std::fflush(stdout);
    }
    MeshDraw::GL::Release();
}

#include "chrome_catalog.h"

int main(int argc,char** argv) {
    if(argc>2) { catalog(argc,argv);return 0; }
    assert(argc==2);
    if(!std::strcmp(argv[1],"--stress")) {
        stress();
        return 0;
    }
    Context ctx(24);
    assert(BufferedDraw::Initialize());
    texture();
    if(!std::strcmp(argv[1],"--bench") || !std::strcmp(argv[1],"--raster")) {
        benchmark(!std::strcmp(argv[1],"--raster"));
        BufferedDraw::Release();assert(glGetError()==GL_NO_ERROR);
        return 0;
    }
    auto* output=std::fopen(argv[1],"wb");assert(output);
    for(int n:{4,17,90,512}) replay(output,n);
    assert(std::fclose(output)==0);
    std::printf("draws %llu bytes %llu\n",(unsigned long long)RenderProfile::draws,(unsigned long long)RenderProfile::bytes);
    BufferedDraw::Release();
    assert(glGetError()==GL_NO_ERROR);
}
