// EGL surfaceless comparison of the production GL terrain passes on synthetic LT1 views.
// Use the shipped GL loader, shaders and matrices. Stand in for the game profiling,
// batch and state wrappers without changing the GL draws or texture operations.
#include "platform/GL/glad.h"
#include "platform/GLFunctions.h"
#include "game/terrain/TowerGrid.h"
#include "rhi/GL/TerrainRenderer.h"
#include "render/RenderState.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace BaselineGL {
TerrainDraw::Result Draw(const TerrainDraw::FrameData&, const std::vector<TerrainDraw::Tile>&);
void Release();
}
extern "C" void DbgLogPublic(const char* s) { std::fprintf(stderr, "%s\n", s); }
namespace BufferedDraw { void Suspend() {} }
namespace RenderProfileGL { void ObserveTexture(unsigned, unsigned) {} void ObserveProgram(unsigned) {} }
namespace RenderProfile {
bool active;
void BufferUpload(std::uint64_t, std::uint64_t) {}
void TextureUpload(unsigned, std::uint64_t, std::uint64_t) {}
void CountDraw(std::uint64_t, std::uint64_t) {}
}
namespace Gfx {
bool TextureMipmaps() { return false; }
void Enable(Cap c) { glEnable(c == Cap::Blend ? GL_BLEND : GL_CULL_FACE); }
void Disable(Cap c) { glDisable(c == Cap::Blend ? GL_BLEND : GL_CULL_FACE); }
void DepthMask(bool on) { glDepthMask(on); }
void BlendFunc(Factor, Factor) { glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); }
void PushAttrib(unsigned) {}
void PopAttrib() { glDisable(GL_BLEND); glDisable(GL_CULL_FACE); glDepthMask(GL_TRUE); }
}

// Only the EGL runtime is required. Values from the EGL 1.5 API.
extern "C" {
void* eglGetPlatformDisplay(unsigned, void*, const std::intptr_t*);
unsigned eglInitialize(void*, int*, int*);
unsigned eglBindAPI(unsigned);
unsigned eglChooseConfig(void*, const int*, void**, int, int*);
void* eglCreatePbufferSurface(void*, void*, const int*);
void* eglCreateContext(void*, void*, void*, const int*);
unsigned eglMakeCurrent(void*, void*, void*, void*);
unsigned eglDestroySurface(void*, void*);
unsigned eglDestroyContext(void*, void*);
unsigned eglTerminate(void*);
Platform::GLProc eglGetProcAddress(const char*);
}

static void Check(bool ok, const char* message)
{
    if (!ok) {
        std::fprintf(stderr, "Terrain GL regression: %s\n", message);
        std::exit(1);
    }
}

constexpr int size = 192;
struct Context {
    void *display, *surface, *context;
    Context() {
        display = eglGetPlatformDisplay(0x31dd, nullptr, nullptr); // EGL_PLATFORM_SURFACELESS_MESA
        Check(display && eglInitialize(display, nullptr, nullptr) && eglBindAPI(0x30a2), "EGL OpenGL");
        const int attrs[]{0x3033,1, 0x3040,8, 0x3024,8, 0x3023,8, 0x3022,8, 0x3021,8, 0x3038};
        void* config = nullptr;
        int count = 0;
        Check(eglChooseConfig(display, attrs, &config, 1, &count) && count, "RGBA8 pbuffer");
        const int dims[]{0x3057,size, 0x3056,size, 0x3038};
        const int version[]{0x3098,3, 0x30fb,3, 0x30fd,1, 0x3038}; // 3.3 core
        surface = eglCreatePbufferSurface(display, config, dims);
        context = eglCreateContext(display, config, nullptr, version);
        Check(context && surface && eglMakeCurrent(display, surface, surface, context), "EGL context");
        Check(Platform::LoadGL33(eglGetProcAddress), "GL 3.3 loader");
        std::printf("%s, %s\n", glGetString(GL_RENDERER), glGetString(GL_VERSION));
    }
    ~Context() {
        Platform::ResetGL33();
        eglMakeCurrent(display, nullptr, nullptr, nullptr);
        eglDestroyContext(display, context);
        eglDestroySurface(display, surface);
        eglTerminate(display);
    }
};
struct View { int x, y, w, h; };
static TowerGrid::Surface grid;
static View expected;
static int uploads;
static PFNGLTEXSUBIMAGE2DPROC subImage;

static void Inspect(GLenum target, GLint level, GLint x, GLint y, GLsizei w, GLsizei h,
                    GLenum format, GLenum type, const void* pixels)
{
    subImage(target, level, x, y, w, h, format, type, pixels);
    GLint active;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    if (active != GL_TEXTURE2) return;
    ++uploads;
    Check(x == expected.x && y == expected.y && w == expected.w && h == expected.h, "upload window");
    GLint width, height;
    glGetTexLevelParameteriv(target, level, GL_TEXTURE_WIDTH, &width);
    glGetTexLevelParameteriv(target, level, GL_TEXTURE_HEIGHT, &height);
    Check(width == TowerGrid::Width && height == TowerGrid::Height, "full texture stride");
    static float gpu[TowerGrid::Count * 4];
    glGetTexImage(target, level, GL_RGBA, GL_FLOAT, gpu);
    for (int j = y; j < y + h; ++j)
        for (int i = x; i < x + w; ++i) {
            const int k = j * width + i;
            Check(std::memcmp(gpu + k*4, grid.light + k*3, 3*sizeof(float)) == 0 &&
                  gpu[k*4+3] == grid.alpha[k], "RGBA32F readback");
        }
}

// glReadPixels starts at the bottom. Keep the full RGBA equality test
// independent of these optional top-down RGB previews.
static void Save(const char* label, int pass, int view, const std::vector<unsigned char>& rgba)
{
    char path[64];
    std::snprintf(path, sizeof(path), "%s/pass%d-view%02d.ppm", label, pass, view);
    FILE* out = std::fopen(path, "wb");
    Check(out && std::fprintf(out, "P6\n%d %d\n255\n", size, size) > 0, "capture header");
    std::array<unsigned char, size*3> row;
    for (int y=size-1; y>=0; --y) {
        for (int x=0; x<size; ++x)
            std::memcpy(row.data()+x*3, rgba.data()+(y*size+x)*4, 3);
        Check(std::fwrite(row.data(), 1, row.size(), out)==row.size(), "capture pixels");
    }
    Check(std::fclose(out)==0, "capture close");
}

static void Run(int pass, bool save)
{
    Context context;
    subImage = glad_glTexSubImage2D;
    glad_glTexSubImage2D = Inspect;
    RenderState::Reset();
    RenderState::Mutable().depthFunction = Gfx::Compare::LessEqual;
    RenderState::SetMatrixMode(Gfx::Matrix::Projection);
    glViewport(0, 0, size, size);
    glPixelStorei(GL_PACK_ALIGNMENT, 8);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 8);
    unsigned char pixels[]{94,31,240,255, 190,220,43,255, 33,200,180,255, 245,45,20,255};
    GLuint tex;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    TerrainDraw::FrameData f;
    f.map = 4;
    f.scale = 1;
    f.alpha = grid.alpha;
    f.light = grid.light;
    f.heights = grid.height;
    int id = 0;
    std::uint64_t beforeBytes = 0, afterBytes = 0, composed = 0, split = 0;
    Check(TerrainRendererGL::Draw(f, {}).drawn && !uploads, "empty pass");
    constexpr View views[]{{148,0,1,1}, {254,0,1,1}, {148,150,1,1}, {254,150,1,1},
                           {170,60,40,40}, {183,67,9,5}, {160,0,80,70}, {148,70,107,3},
                           {229,0,1,151}, {170,60,40,40}};
    for (auto v : views) {
        ++id;
        for (int k = 0; k < TowerGrid::Count; ++k) {
            grid.alpha[k] = ((k + id) % 7) * .125f;
            for (int c = 0; c < 3; ++c)
                grid.light[3*k+c] = ((k * 13 + c * 77 + id * 31) % 281) / 255.f;
        }
        f.compose = (id + pass) % 2;
        f.textureEpoch = id / 4;
        RenderState::LoadIdentity();
        RenderState::Ortho(v.x, v.x + v.w, v.y, v.y + v.h, -1, 1);
        std::vector<TerrainDraw::Tile> tiles;
        for (int y=v.y; y<v.y+v.h; ++y)
            for (int x=v.x; x<v.x+v.w; ++x) {
                if (id == 7 && (x + y) % 3 && x > v.x && x < v.x + v.w - 1) continue;
                auto& t = tiles.emplace_back();
                t.x = x;
                t.y = y;
                t.base = t.upper = {tex, 35, 2, 2, 4, pixels};
                if ((x+y+id) % 2) t.layer = TerrainDraw::Layer::Alpha;
                for (int i = 0; i < 4; ++i) {
                    const int u = i == 1 || i == 2, w = i >= 2;
                    t.indices[i] = TowerGrid::Index(x+u, y+w);
                    t.positions[i][0] = x+u;
                    t.positions[i][1] = y+w;
                    t.uv[i][0] = u;
                    t.uv[i][1] = w;
                    t.uv[i][2] = 1-u;
                    t.uv[i][3] = 1-w;
                }
            }
        if (pass) std::reverse(tiles.begin(), tiles.end());
        auto draw = [&](auto render, View window) {
            uploads = 0;
            expected = window;
            glClear(GL_COLOR_BUFFER_BIT);
            auto result = render(f, tiles);
            Check(result.drawn, result.reason);
            Check(uploads == 1 && result.lightBytes == std::uint64_t(window.w*window.h*16), "bytes");
            GLint alignment;
            glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
            Check(alignment == 8, "unpack state");
            std::vector<unsigned char> rgba(size*size*4);
            glReadPixels(0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
            Check(glGetError() == GL_NO_ERROR, "GL error");
            bool color = false;
            for (std::size_t i = 0; i < rgba.size(); i += 4) color |= rgba[i] || rgba[i+1] || rgba[i+2];
            Check(color, "blank frame");
            composed += result.composedTiles;
            split += result.splitTiles;
            if (render == BaselineGL::Draw) beforeBytes += result.lightBytes;
            else afterBytes += result.lightBytes;
            return rgba;
        };
        auto ref = draw(BaselineGL::Draw, {0, v.y, TowerGrid::Width, v.h+1});
        auto candidate = draw(TerrainRendererGL::Draw, {v.x-TowerGrid::Left, v.y, v.w+1, v.h+1});
        if (save) {
            Save("original", pass, id, ref);
            Save("current", pass, id, candidate);
        }
        Check(ref == candidate, "framebuffer");
        tiles.front().indices[1]++;
        uploads = 0;
        Check(!TerrainRendererGL::Draw(f,tiles).drawn && !uploads, "invalid geometry fallback");
    }
    BaselineGL::Release();
    TerrainRendererGL::Release();
    glDeleteTextures(1,&tex);
    Check(glGetError() == GL_NO_ERROR, "release");
    Check(composed && split && afterBytes < beforeBytes, "alpha paths and upload savings");
    std::printf("PASS %d views, %d RGBA pixels matched, %llu -> %llu light bytes\n", id, size*size*id,
                static_cast<unsigned long long>(beforeBytes), static_cast<unsigned long long>(afterBytes));
}

int main(int argc, char** argv)
{
    const bool save = argc==2 && std::strcmp(argv[1],"--save")==0;
    Run(0, save);
    Run(1, save); // new context, draw order and alpha composition
}
