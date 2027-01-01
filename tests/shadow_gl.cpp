// Inspect the actual pre-upload vertices and batch boundaries in the GL
// implementation, then read back both the depth map and composite.
#include <rhi/GL/ShadowMap.cpp>
#include "gl_context.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <ctime>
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
#include "shadow_mesh.h"

static void record(std::FILE* out)
{
    auto write=[&](const auto& item) { assert(std::fwrite(&item,sizeof(item),1,out)==1); };
    write(casters.size());
    if (!casters.empty())
        assert(std::fwrite(casters.data(),sizeof(CasterVertex),casters.size(),out)==casters.size());
    write(batches.size());
    for (auto& b:batches) {
        write(b.texture); write(b.textured); write(b.first); write(b.count);
    }
}
static void bench()
{
    for (int mode:{4,5,6,7}) for (int count:{4,96,1024}) {
        int loops=2000000/count;
        auto a=std::clock();
        for (int i=0;i<loops;++i) {
            casters.clear();
            batches.clear();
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
        casters.clear(); batches.clear();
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
        total+=casters.size();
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
    for (int view=0;view<4;++view) {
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
        record(out);
        GfxDevice::GL::ShadowScene(false,nullptr,0);
        assert(!failed && shadowTexture && depthTexture && glGetError()==GL_NO_ERROR);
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
    std::printf("%zu caster vertices, 4 shadow maps and RGBA composites\n",total);
}
