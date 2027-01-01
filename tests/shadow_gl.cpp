// Inspect the actual pre-upload vertices and batch boundaries in the GL
// implementation, then read back both the depth map and composite.
#include <rhi/GL/ShadowMap.cpp>
#include "gl_context.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <ctime>
#include <cmath>
#include <limits>
#include <random>

extern "C" void DbgLogPublic(const char* line) { std::fprintf(stderr,"%s\n",line); }
namespace BufferedDraw { void Suspend() {} }
using namespace ShadowMapGL;
using Vertex = BufferedDraw::Vertex;

static std::array<Vertex,1024> input;
static void prepare()
{
    std::mt19937 rng(8906);
    for (auto& v:input) {
        for (float& x:v.position) x=(int(rng()%1024)-512)*1.25f;
        v.position[2]=150.f+float(rng()%120);
        for (float& x:v.uv) x=(int(rng()%33)-16)*.0625f;
        v.color[3]=rng()%2 ? 1.f : .99f;
    }
    RenderState::Reset();
    auto& s=RenderState::Mutable();
    s.caps[RenderState::CapIndex(Gfx::Cap::DepthTest)]=true;
    s.viewport[2]=s.viewport[3]=size;
    RenderState::SetMatrixMode(Gfx::Matrix::Projection);
    RenderState::Ortho(-1100,1100,-1100,1100,-1200,1200);
    RenderState::SetMatrixMode(Gfx::Matrix::ModelView);
    float focus[3]{};
    GfxDevice::GL::ShadowScene(true,focus,.7f);
    assert(Capturing());
}
static void clearCasters() {
    casters.clear();
    batches.clear();
#ifndef LINEAR_SHADOW_REFERENCE
    casterIndices.clear();
#endif
}
static std::size_t submitted() {
    std::size_t count=0;
    for(const auto& b:batches) count+=b.count;
    return count;
}
#include "shadow_mesh.h"

static void record(std::FILE* out)
{
    auto write=[&](const auto& item) { assert(std::fwrite(&item,sizeof(item),1,out)==1); };
    // Compare the triangles the GL commands address, not the physical
    // order of the compact buffers. Check material boundaries separately.
    std::vector<CasterVertex> ordered;
    ordered.reserve(submitted());
    for (const auto& v:casters) {
        for(float x:v.position) assert(std::isfinite(x));
        for(float x:v.uv) assert(std::isfinite(x));
    }
    std::size_t elements=0;
    for (std::size_t i=0;i<batches.size();++i) {
        const auto& b=batches[i];
        auto end=i+1<batches.size()?batches[i+1].first:casters.size();
        assert(b.first<end && end<=casters.size() && b.count%3==0);
#ifndef LINEAR_SHADOW_REFERENCE
        if (b.indexed) {
            assert(end-b.first<=std::numeric_limits<CasterIndex>::max());
            for(std::size_t j=0;j<b.count;++j) {
                auto vertex=b.first+casterIndices.at(elements++);
                assert(vertex<end);
                ordered.push_back(casters[vertex]);
            }
            continue;
        }
#endif
        assert(b.first+b.count==end);
        ordered.insert(ordered.end(),casters.begin()+b.first,casters.begin()+end);
    }
#ifndef LINEAR_SHADOW_REFERENCE
    assert(elements==casterIndices.size());
    assert(casters.size()*sizeof(CasterVertex)+elements*sizeof(CasterIndex)<=ordered.size()*sizeof(CasterVertex));
#endif
    write(ordered.size());
    if (!ordered.empty())
        assert(std::fwrite(ordered.data(),sizeof(CasterVertex),ordered.size(),out)==ordered.size());
    write(batches.size());
    std::size_t first=0;
    for (const auto& b:batches) {
        write(b.texture); write(b.textured); write(first); write(b.count);
        first+=b.count;
    }
}
static void boundaries(ShadowFixture& f)
{
    // The last regular batch is untextured. Exercise a full local index
    // range, then overflow the next material while preserving one draw.
    auto& textured=RenderState::Mutable().caps[RenderState::CapIndex(Gfx::Cap::Texture2D)];
    RenderState::LoadIdentity();
    RenderState::Translate(-870.f,-940.f,240.f);
    auto small=input;
    for(float& x:f.xyz) x*=.03f;
    for(auto& v:small) for(float& x:v.position) x*=.03f;
    for(int pass=0;pass<2;++pass) {
        textured=(pass==0);
        for(int i=0;i<63;++i) {
            RenderState::Translate(2,-1,0);
            f.draw(1024,textured?2:1,i%2);
        }
        CaptureImmediate(4,small.data(),1023);  // 63*1024+1023=65535
#ifndef LINEAR_SHADOW_REFERENCE
        assert(batches.back().indexed);
#endif
        if(pass) {
            CaptureImmediate(4,small.data(),3);
#ifndef LINEAR_SHADOW_REFERENCE
            assert(!batches.back().indexed);
#endif
        }
    }
    // Start, abandon, and restart indexing in the same material run.
    textured=true;
    f.draw(4,2,false);
    const auto count=batches.size();
    CaptureImmediate(4,small.data(),300);
#ifndef LINEAR_SHADOW_REFERENCE
    assert(!batches.back().indexed);
#endif
    f.draw(1024,2,true);
    assert(batches.size()==count);
#ifndef LINEAR_SHADOW_REFERENCE
    assert(batches.back().indexed);
#endif
}

static void bench()
{
    for (int mode:{4,5,6,7}) for (int count:{4,96,1024}) {
        int loops=2000000/count;
        auto a=std::clock();
        for (int i=0;i<loops;++i) {
            clearCasters();
            CaptureImmediate(mode,input.data(),count);
        }
        double ns=1e9*(std::clock()-a)/CLOCKS_PER_SEC/loops;
        std::printf("%d-%d %.3f\n",mode,count,ns);
    }
}
int main(int argc,char** argv)
{
    assert(argc==2);
    if (std::strcmp(argv[1],"--bench")==0) { prepare(); bench(); return 0; }
    if (std::strcmp(argv[1],"--mesh-bench")==0) { benchMeshes(); return 0; }
    Context ctx(24);
    prepare();
    ShadowFixture fixture;
    std::FILE* out=std::fopen(argv[1],"wb");
    assert(out);
    auto& s=RenderState::Mutable();
    auto& textured=s.caps[RenderState::CapIndex(Gfx::Cap::Texture2D)];
    std::size_t total=0;
    for (int mode:{0,4,5,6,7,8}) for (int count=0;count<=65;++count) {
        clearCasters();
        // Reusing storage must fully overwrite all five components.
        casters.resize(2048);
        for(auto& v:casters) {
            for(float& x:v.position) x=std::numeric_limits<float>::quiet_NaN();
            for(float& x:v.uv) x=std::numeric_limits<float>::quiet_NaN();
        }
        casters.clear();
        for (int variant=0;variant<7;++variant) {
            textured=variant<4;
            s.texture=variant/2;
            RenderState::Translate(.25f,-1.25f,.5f);
            RenderState::Rotate(.75f,1,2,3);
            auto& alpha=input[count?count-1:0].color[3];
            const float saved=alpha;
            if (variant==3) alpha=.989f;
            auto before=casters.size();
            CaptureImmediate(mode,input.data(),count);
            if (variant==3) assert(before==casters.size());
            alpha=saved;
            if (variant==5) {
                fixture.draw(1+count,1,false);
                fixture.draw(1+count,2,count%2);
                fixture.draw(1+count,2,true,.989f);
                fixture.draw(1+count,4,false);
            }
        }
        record(out);
        total+=submitted();
    }

    GLuint tex;
    glGenTextures(1,&tex);
    glBindTexture(GL_TEXTURE_2D,tex);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    const unsigned char pixels[]{255,255,255,255,255,255,255,0,255,255,255,0,255,255,255,255};
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,2,2,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
    std::vector<float> depth(ShadowLight::Size*ShadowLight::Size);
    std::vector<unsigned char> rgba(size*size*4);
    const auto drawBase=glad_glDrawElementsBaseVertex;
    const auto subData=glad_glBufferSubData;
    for (int view=0;view<4;++view) {
        // A context without either required entry point stays entirely direct.
        glad_glDrawElementsBaseVertex=view==0?nullptr:drawBase;
        glad_glBufferSubData=view==1?nullptr:subData;
        RenderState::LoadIdentity();
        float focus[]{view*50.f,10.f,5.f};
        GfxDevice::GL::ShadowScene(true,focus,.7f);
        glViewport(0,0,size,size);
        glClearColor(1,1,1,1);
        glClearDepth(.5);
        glClear(GL_DEPTH_BUFFER_BIT|GL_COLOR_BUFFER_BIT);
        glClearDepth(1.);
        for (int mode=4;mode<=7;++mode) {
            s.texture=tex;
            textured=(mode+view)%2;
            RenderState::Rotate(7.f+view*5,0,0,1);
            CaptureImmediate(mode,input.data()+mode*90,37+view);
            fixture.draw(25+mode,textured ? 2 : 1,view%2,.99f);
        }
        if(view==3) boundaries(fixture);
#ifndef LINEAR_SHADOW_REFERENCE
        assert(casterIndices.empty()==(view<2));
#endif
        record(out);
        GLuint vao=0,ebo=0;
        if(view==3) {
            glGenVertexArrays(1,&vao);glGenBuffers(1,&ebo);
            glBindVertexArray(vao);glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,ebo);
        }
        GfxDevice::GL::ShadowScene(false,nullptr,0);
        if(view==3) {
            GLint a=0,e=0;
            glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&a);glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING,&e);
            assert(GLuint(a)==vao && GLuint(e)==ebo);
            glDeleteVertexArrays(1,&vao);glDeleteBuffers(1,&ebo);
        }
        assert(!failed && shadowTexture && depthTexture && glGetError()==GL_NO_ERROR);
        glBindBuffer(GL_COPY_READ_BUFFER,casterBuffer);
        GLint bufferBytes=0;
        glGetBufferParameteriv(GL_COPY_READ_BUFFER,GL_BUFFER_SIZE,&bufferBytes);
        const auto vertexBytes=casters.size()*sizeof(CasterVertex);
        std::size_t expected=vertexBytes;
#ifndef LINEAR_SHADOW_REFERENCE
        expected+=casterIndices.size()*sizeof(CasterIndex);
#endif
        assert(std::size_t(bufferBytes)==expected);
        std::vector<unsigned char> bytes(expected);
        glGetBufferSubData(GL_COPY_READ_BUFFER,0,expected,bytes.data());
        assert(!std::memcmp(bytes.data(),casters.data(),vertexBytes));
#ifndef LINEAR_SHADOW_REFERENCE
        if(!casterIndices.empty())
            assert(!std::memcmp(bytes.data()+vertexBytes,casterIndices.data(),expected-vertexBytes));
#endif
        glBindBuffer(GL_COPY_READ_BUFFER,0);
        glReadPixels(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());
        glBindTexture(GL_TEXTURE_2D,shadowTexture);
        glGetTexImage(GL_TEXTURE_2D,0,GL_DEPTH_COMPONENT,GL_FLOAT,depth.data());
        assert(glGetError()==GL_NO_ERROR);
        auto n=std::count_if(depth.begin(),depth.end(),[](float z){return z<1.f;});
        auto shaded=std::count_if(rgba.begin(),rgba.end(),[](unsigned char c){return c<255;});
        std::printf("view %d: %zu depth, %zu shaded channels\n",view,std::size_t(n),std::size_t(shaded));
        assert(n>0 && n<depth.size() && shaded>0 && shaded<3*size*size);
        assert(std::fwrite(depth.data(),sizeof(float),depth.size(),out)==depth.size());
        assert(std::fwrite(rgba.data(),1,rgba.size(),out)==rgba.size());
    }
    MeshDraw::GL::Release();
    assert(!std::fclose(out));
    std::printf("%zu initial corners, four shadow maps and composites including index boundaries\n",total);
    return 0;
}
