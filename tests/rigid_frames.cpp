// Capture the game's rigid gear vertex stream. The deterministic orthographic
// rasterizer tests positions, depth, triangle order and interpolated RGB without
// needing the client data files, window system or a particular GPU.
#include "render/entity/PaladinLance.h"
#include "render/entity/PaladinShield.h"
#include <array>
#include <ctime>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

using Point = PaladinLighting::Vec;
using PaladinLighting::Light;
enum class Primitive { Triangles };
struct Corner { Point p, rgb; };
static std::array<Corner, 1047*3> stream;
static std::size_t used;
static Point color;
static void Begin(Primitive) { used=0; }
static void Color3f(float r,float g,float b) { color={r,g,b}; }
static void Vertex3f(float x,float y,float z) { stream.at(used++)={{x,y,z},color}; }
static void End() {}

// Extracted unmodified from PaladinVisuals.cpp by check_rigid.py.
#include "DrawRigid.inc"

struct View {
    const char* name;
    Point terrain;
    float turn, tilt;
};
constexpr View views[] = {
    {"front", {.576f,.670f,.665f}, 0, 0},
    {"dark",  {.013f,.141f,.139f}, .83f, .22f},
    {"fire",  {4,2,.3f}, -.61f, -.28f},
    {"back",  {.46f,.57f,.66f}, 2.82f, -.15f}
};
constexpr Point anchor{20100,7500,110};

static void draw(bool shield,const View& v,float delta=0) {
    const float a=v.turn+delta, b=v.tilt;
    const float c=std::cos(a), s=std::sin(a), u=std::cos(b), t=std::sin(b);
    const float transform[3][4]={
        {c,s*t,s*u,anchor.x}, {0,u,-t,anchor.y}, {-s,c*t,c*u,anchor.z}
    };
    const Light light(anchor+Point{0,0,1100},v.terrain);
    if (shield) DrawRigid(PaladinShield::geometry(),transform,light,true);
    else DrawRigid(PaladinLance::geometry(),transform,light,false);
    if (used!=(shield ? 1047 : 320)*3) std::abort();
}

static void frame(bool shield,const View& v) {
    draw(shield,v);
    const int w=shield?384:224, h=shield?384:544;
    std::vector<float> depth(w*h,-1.e6f);
    std::vector<unsigned char> image(w*h*3,0);
    for (std::size_t i=0;i<used;i++) {
        auto& q=stream[i];
        if (!std::isfinite(q.p.x+q.p.y+q.p.z+q.rgb.x+q.rgb.y+q.rgb.z)) std::abort();
        q.p=q.p-anchor;
        q.p.x=w*.5f+q.p.x*(shield?3.8f:2.f);
        q.p.y=shield ? h*.5f-q.p.y*3.8f : 495.f+q.p.y*2.f;
        if (q.p.x<1 || q.p.x>=w-1 || q.p.y<1 || q.p.y>=h-1) std::abort();
    }
    auto cross=[](Point a,Point b){return a.x*b.y-a.y*b.x;};
    for (std::size_t i=0;i<used;i+=3) {
        const auto& a=stream[i];
        const auto& b=stream[i+1];
        const auto& c=stream[i+2];
        const auto u=b.p-a.p, t=c.p-a.p;
        const float area=cross(u,t);
        if (area==0) continue;
        int left=std::max(0,int(std::min({a.p.x,b.p.x,c.p.x})));
        int right=std::min(w-1,int(std::max({a.p.x,b.p.x,c.p.x})));
        int top=std::max(0,int(std::min({a.p.y,b.p.y,c.p.y})));
        int bottom=std::min(h-1,int(std::max({a.p.y,b.p.y,c.p.y})));
        for (int y=top;y<=bottom;y++) for (int x=left;x<=right;x++) {
            const Point d=Point{x+.5f,y+.5f,0}-a.p;
            const float j=cross(d,t)/area, k=cross(u,d)/area;
            if (j<0 || k<0 || j+k>1) continue;
            const float z=a.p.z+j*u.z+k*t.z;
            const int idx=y*w+x;
            if (z<=depth[idx]) continue;
            depth[idx]=z;
            const auto rgb=PaladinLighting::bounded(a.rgb*(1-j-k)+b.rgb*j+c.rgb*k);
            int p=idx*3;
            for (float f:{rgb.x,rgb.y,rgb.z}) image[p++]=static_cast<unsigned char>(f*255+.5f);
        }
    }
    const std::string name=std::string(shield?"shield-":"lance-")+v.name;
    std::ofstream file(name+".ppm",std::ios::binary);
    file<<"P6\n"<<w<<' '<<h<<"\n255\n";
    file.write(reinterpret_cast<const char*>(image.data()),image.size());
    file.close();
    if (!file) std::abort();
}

int main(int argc,char**) {
    if (argc==1) {
        for (auto& v:views) for (bool shield:{false,true}) frame(shield,v);
        return 0;
    }
    constexpr int n=300;
    float sink=0;
    for (int i=0;i<32;++i) draw(i%2,views[i%4],.001f*i);
    const auto start=std::clock();
    for (int i=0;i<n;++i) for (bool shield:{false,true}) {
        draw(shield,views[i%4],.001f*i);
        sink+=stream[i%used].rgb.x;
    }
    const double us=1.e6*(std::clock()-start)/CLOCKS_PER_SEC/n;
    std::printf("%.3f %.6f\n",us,sink);
}
