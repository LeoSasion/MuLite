#pragma once
#include <chrono>
// Include the actual mesh dispatch. Stop at the non-shadow color draw.
// Topology, GL buffers and shadow capture all run as in the client.
#include "rhi/Api.h"
#include "assets/model/BMDFileTypes.h"
#include <cstdlib>
namespace RenderProfile {
bool active=false;
void BufferUpload(std::uint64_t,std::uint64_t) { std::abort(); }
}
namespace Skinning {
void ResidentLayout(unsigned) {}
bool DrawResident(const ResidentDraw&) { return true; }
bool Draw(const void*,const void*,unsigned,const BufferedDraw::Vertex*,const int*,const int*,
          std::size_t,std::size_t,const float*,int,const float*,bool,const float*) { return true; }
void Release() {}
}
namespace BufferedDraw {
Vertex CaptureAttributes(bool,bool) { std::abort(); }
void DrawIndexed(unsigned,unsigned,const Vertex*,std::size_t,std::size_t,const Vertex*) { std::abort(); }
}

struct ShadowFixture {
    static constexpr int capacity=1024;
    std::array<float,capacity*3> xyz;
    std::array<float,capacity*2> uv;
    std::array<unsigned char,capacity*16> raw{};
    std::array<short,9*capacity> faces;
    BufferedDraw::Vertex attributes{};
    MeshDraw::Input mesh{};
    ShadowFixture() {
        static_assert(sizeof(short)*9==BmdFile::TriangleBytes);
        for (int i=0;i<capacity;++i) {
            std::copy_n(input[i].position,3,xyz.data()+i*3);
            std::copy_n(input[i].uv,2,uv.data()+i*2);
            for (int k=0;k<3;++k) {
                const short index=short((i+k)%capacity);
                faces[9*i+k]=index;
                faces[9*i+3+k]=index;
                faces[9*i+6+k]=(index*3)%capacity;
            }
        }
        attributes.color[3]=1.f;
        mesh.attributes=&attributes;
        mesh.key=faces.data();
        mesh.faces=reinterpret_cast<const unsigned char*>(faces.data());
        mesh.positionCount=mesh.normalCount=mesh.uvCount=capacity;
        mesh.positions=xyz.data();
        mesh.uv=mesh.chromeUV=uv.data();
        mesh.bodyLight=attributes.color;
        mesh.rawVertices=raw.data();
        mesh.u=.137f; mesh.v=-.063f;
    }
    void draw(int count,int mode,bool offset,float alpha=1.f) {
        mesh.faceCount=count;
        mesh.mode=mode;
        mesh.offset=offset;
        mesh.alpha=attributes.color[3]=alpha;
        mesh.uv=mode==2 ? uv.data() : nullptr;
        const auto before=casters.size();
        assert(MeshDraw::GL::Draw(mesh));
        assert(casters.size()==before+(mode!=4 && alpha>=.99f ? 3*count : 0));
    }
};
static void benchMeshes() {
    Context ctx(24);
    prepare();
    ShadowFixture fixture;
    int count,mode;
    std::puts("ready");
    std::fflush(stdout);
    while (std::scanf("%d%d",&count,&mode)==2) {
        assert(count>0 && count<=ShadowFixture::capacity && (mode==1 || mode==2));
        const int loops=15000/count;
        casters.clear();batches.clear();
        fixture.draw(count,mode,true);
        const auto start=std::chrono::steady_clock::now();
        for (int i=0;i<loops;++i) {
            casters.clear();
            batches.clear();
            fixture.draw(count,mode,i%2);
        }
        const auto ns=std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-start).count()/loops;
        std::printf("%.3f\n",ns);
        std::fflush(stdout);
    }
    MeshDraw::GL::Release();
}
