// Synthetic full-pbuffer visibility check at the decoded texture boundary.
#include "platform/GL/glad.h"
#include "gl_context.h"
#include <array>
#include <cstring>
#include <vector>

static GLuint Shader(GLenum kind, const char* code) {
    GLuint shader = glCreateShader(kind);
    glShaderSource(shader, 1, &code, nullptr);
    glCompileShader(shader);
    int ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    Check(ok, "compile");
    return shader;
}

struct Image {
    int w, h, c, pitch, rows;
    std::vector<unsigned char> data;
    explicit Image(FILE* input) {
        int header[4];
        Check(std::fread(header, sizeof(header), 1, input) && header[0] == 1, "header");
        w = header[1]; h = header[2]; c = header[3];
        Check(w > 0 && h > 0 && w <= 4096 && h <= 4096 && (c == 3 || c == 4), "dimensions");
        for (pitch = 1; pitch < w; pitch *= 2) {}
        for (rows = 1; rows < h; rows *= 2) {}
        data.resize(pitch * rows * c);
        for (int y = 0; y < h; ++y)
            Check(std::fread(data.data() + y*pitch*c, w*c, 1, input), "pixels");
    }
};

int main(int argc, char** argv) {
    Check(argc == 4, "two texture dumps and count");
    Context gl;
    const char* vert = R"(#version 330 core
out vec2 uv;
uniform vec2 uvScale;
void main() {
    vec2 coord=vec2((gl_VertexID<<1)&2,gl_VertexID&2);
    gl_Position=vec4(coord*2.0-1.0,0.0,1.0);
    uv=coord*uvScale;
})";
    const char* frag = R"(#version 330 core
in vec2 uv;
out vec4 rgb;
uniform sampler2D image;
uniform bool premul;
void main() {
   vec4 src=texture(image,uv);
   rgb=premul ? vec4(src.rgb*src.a,src.a) : src;
})";
    auto program = glCreateProgram();
    auto vertex = Shader(GL_VERTEX_SHADER, vert);
    auto fragment = Shader(GL_FRAGMENT_SHADER, frag);
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glDeleteShader(vertex);
    glDeleteShader(fragment);
    glLinkProgram(program);
    int ok=0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    Check(ok, "link");
    glUseProgram(program);
    GLuint array;
    glGenVertexArrays(1, &array);
    glBindVertexArray(array);
    glViewport(0, 0, size, size);
    glEnable(GL_BLEND);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    GLuint texture;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    std::FILE* a = std::fopen(argv[1], "rb");
    std::FILE* b = std::fopen(argv[2], "rb");
    Check(a && b,"captures");
    int cases=0, count=0, half=0, zero=0;
    auto render = [&](const Image& t, int pass) {
        glClearColor(0.20f, 0.25f, 0.14f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);
        glBlendFunc(pass == 2 ? GL_ONE : GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glUniform1i(glGetUniformLocation(program,"premul"), pass == 2);
        glUniform2f(glGetUniformLocation(program,"uvScale"), float(t.w)/t.pitch, float(t.h)/t.rows);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, pass ? GL_LINEAR : GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, pass ? GL_LINEAR : GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, t.pitch, t.rows, 0,
                     t.c == 4 ? GL_RGBA : GL_RGB, GL_UNSIGNED_BYTE, t.data.data());
        glDrawArrays(GL_TRIANGLES,0,3);
        std::array<unsigned char,size*size*4> pixels;
        glReadPixels(0,0,size,size,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
        Check(glGetError()==GL_NO_ERROR, "GL samples");
        return pixels;
    };
    for (int n=0; n<std::atoi(argv[3]); ++n) {
        Image x(a), y(b);
        Check(x.w==y.w && x.h==y.h && x.c==y.c && x.data==y.data, "padded bytes");
        count += x.w*x.h;
        if(x.c == 4) for(int j=0; j<x.h; ++j)for(int i=0; i<x.w; ++i) {
            int alpha=x.data[(j*x.pitch+i)*4+3];
            if(alpha==0) ++zero;
            else if(alpha!=255) ++half;
        }
        for(int pass=0; pass<3; ++pass) {
            Check(render(x,pass)==render(y,pass), "RGBA mismatch");
            ++cases;
        }
    }
    std::fclose(a);
    std::fclose(b);
    glDeleteTextures(1, &texture);
    glDeleteVertexArrays(1, &array);
    glUseProgram(0);
    glDeleteProgram(program);
    std::printf("PASS texels=%d semi=%d transparent=%d frames=%d framebuffer_pixels=%d\n",
                count,half,zero,cases,cases*size*size);
}
