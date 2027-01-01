// Use the released geometry with deterministic test poses, chrome UVs and texture.
#include "assets/model/CompactModel.h"
#include <fstream>
#include <iterator>

static unsigned total=0,nonempty=0,lit=0,corners=0,hits=0;
static std::uint64_t sent=0;
static void replayMesh(const BmdFile::MeshHeader& h,int bones,const unsigned char* data,std::FILE* out) {
    ++total;
    if(!h.TriangleCount || !h.VertexCount || !h.NormalCount || !h.TexCoordCount || !bones) return;
    ++nonempty;
    MeshDraw::Input input{};
    input.model=&h;input.key=&input;
    MeshTopology::Forget(input.key);
    input.positionCount=h.VertexCount;input.normalCount=h.NormalCount;input.uvCount=h.TexCoordCount;
    input.faceCount=h.TriangleCount;input.rawVertices=data;
    input.rawNormals=data+16*h.VertexCount;
    input.uv=reinterpret_cast<const float*>(input.rawNormals+20*h.NormalCount);
    input.faces=reinterpret_cast<const unsigned char*>(input.uv)+8*h.TexCoordCount;
    std::vector<float> world(3*h.VertexCount),light(h.NormalCount,.9f),uv(2*h.NormalCount);
    std::vector<float> matrices(12*bones);
    for(int i=0;i<bones;++i) {
        const float r[]{.89f,-.24f,.19f,0.f, .3f,.82f,-.21f,0.f, -.08f,.17f,.92f,0.f};
        std::copy_n(r,12,&matrices[i*12]);
    }
    float bound=0;
    for(int i=0;i<h.VertexCount;++i) {
        const float* p=Skinning::Pose::XyzOf(data,16,i);
        for(int k=0;k<3;++k) {
            float v=p[0]*matrices[4*k]+p[1]*matrices[4*k+1]+p[2]*matrices[4*k+2];
            world[i*3+k]=v;
            bound=std::max(bound,std::abs(v));
        }
    }
    if(bound==0.f) bound=1.f;
    const float scale=.95f/bound;
    for(auto& v:world) v*=scale;
    for(int i=0;i<h.NormalCount;++i) {
        const float* p=Skinning::Pose::XyzOf(input.rawNormals,20,i);
        uv[i*2]=p[0]*.8f+p[2]*.4f+.13f;
        uv[i*2+1]=p[1]*.45f-p[2]*.61f-.21f;
    }
    const float o[]{0,0,0},d[]{0,0,1},c[]{.8f,.4f,.2f},t[]{1.2f,.42f,.86f};
    input.positions=world.data();input.chromeUV=uv.data();input.bodyLight=t;input.alpha=.84f;
    Skinning::Source src{input.key,data,input.rawNormals,world.data(),light.data(),h.VertexCount,h.NormalCount};
    Skinning::Capture(input.model,matrices.data(),bones,scale,1.f,o,d,c,&src,1);
    input.mode=2;assert(MeshDraw::GL::Draw(input));
    glClear(GL_COLOR_BUFFER_BIT);
    auto before=RenderProfile::bytes;
    input.mode=4;assert(MeshDraw::GL::Draw(input));
    auto bytes=RenderProfile::bytes-before;
    sent+=bytes;
    auto n=MeshTopology::Get(input)->corners.size();
    corners+=n;
    hits+=(bytes==n*8+16);
    std::array<unsigned char,size*size*4> rgba{};
    glReadPixels(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,rgba.data());
    assert(glGetError()==GL_NO_ERROR);
    lit+=std::any_of(rgba.begin(),rgba.end(),[](auto c){return c!=0;});
    auto v=BufferedDraw::CaptureAttributes();
    assert(std::fwrite(&v,sizeof(v),1,out)==1 && std::fwrite(rgba.data(),rgba.size(),1,out)==1);
    Skinning::Invalidate();
    MeshTopology::Forget(input.key);
}
static void catalog(int argc,char** argv) {
    Context ctx(24);assert(BufferedDraw::Initialize());texture();
    auto* out=std::fopen(argv[1],"wb");assert(out);
    for(int i=2;i<argc;++i) {
        std::ifstream f(argv[i], std::ios::binary);
        std::vector<unsigned char> in((std::istreambuf_iterator<char>(f)),{}),raw;
        assert(BmdFile::Reader::Unpack(in.data(),in.size(),raw));
        assert(raw.size()>=sizeof(BmdFile::Header));
        BmdFile::Header hd;std::memcpy(&hd,raw.data(),sizeof(hd));
        auto* p=raw.data()+sizeof(hd);
        for(int j=0;j<hd.MeshCount;++j) {
            assert(raw.data()+raw.size()-p>=int(sizeof(BmdFile::MeshHeader)));
            BmdFile::MeshHeader h;std::memcpy(&h,p,sizeof(h));p+=sizeof(h);
            const auto bytes=h.VertexCount*16+h.NormalCount*20+h.TexCoordCount*8+h.TriangleCount*18;
            assert(bytes>=0 && raw.data()+raw.size()-p>=bytes+32);
            std::vector<unsigned char> aligned(p,p+bytes);
            replayMesh(h,hd.BoneCount,aligned.data(),out);
            p+=bytes+32;
        }
    }
    assert(!std::fclose(out));
    assert(total==570 && total==nonempty && lit==total && corners==49574);
    MeshDraw::GL::Release();BufferedDraw::Release();
    std::printf("%d models %u meshes %u nonempty %u nonblack %u corners %u fast path %llu chrome bytes\n",
        argc-2,total,nonempty,lit,corners,hits,(unsigned long long)sent);
}
