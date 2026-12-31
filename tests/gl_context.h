#pragma once
#include "platform/GLFunctions.h"
#include <cstdio>
#include <cstdlib>
#include <cstdint>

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
        std::fprintf(stderr, "GL regression: %s\n", message);
        std::exit(1);
    }
}

constexpr int size = 192;
struct Context {
    void *display, *surface, *context;
    explicit Context(int depth=0) {
        display = eglGetPlatformDisplay(0x31dd, nullptr, nullptr); // EGL_PLATFORM_SURFACELESS_MESA
        Check(display && eglInitialize(display, nullptr, nullptr) && eglBindAPI(0x30a2), "EGL OpenGL");
        const int attrs[]{0x3033,1, 0x3040,8, 0x3024,8, 0x3023,8, 0x3022,8, 0x3021,8, 0x3025,depth, 0x3038};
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
