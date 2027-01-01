// Compare complete texture payloads at the ImageCodec boundary. No GL context.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "render/Texture/ImageCodec.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <vector>

using Bytes = std::vector<unsigned char>;
using namespace ImageCodec;

struct Texture {
    Bytes payload;
    Format format;
};

Texture Load(const char* name) {
    auto* fp = std::fopen(name, "rb");
    assert(fp);
    const char* ext = std::strrchr(name, '.');
    assert(ext);
    bool jpeg = ext[3] == 'j' || ext[3] == 'J';
    const int prefix = jpeg ? 24 : 4;
    assert(std::fseek(fp, 0, SEEK_END) == 0);
    auto length = std::ftell(fp) - prefix;
    assert(length > 18 && std::fseek(fp, prefix, SEEK_SET) == 0);
    Texture t{Bytes(size_t(length) + 2), jpeg ? Format::Jpeg : Format::Tga32};
    assert(std::fread(t.payload.data(), 1, length, fp) == size_t(length));
    std::fclose(fp);
    return t;
}

bool DecodeOne(Texture& t, Image& image, int limit = 4096) {
    return DecodeBuffer(t.payload.data(), t.payload.size() - 2, t.format, limit, image);
}

void Emit(Texture t, std::FILE* file, int limit = 4096, bool required = false) {
    Image image;
    bool ok = DecodeOne(t, image, limit);
    assert(!required || ok);
    int result[]{ok, image.width, image.height, image.channels};
    assert(std::fwrite(result, sizeof(result), 1, file) == 1);
    if (!ok) return;
    const size_t bytes = size_t(image.width) * image.height * image.channels;
    assert(std::fwrite(image.pixels, 1, bytes, file) == bytes);
}

void Variants(std::FILE* file) {
    for (int width : {1, 3, 31, 64}) {
        const int height = 5;
        Texture t{Bytes(18 + width * height * 4 + 26 + 2), Format::Tga32};
        auto& b = t.payload;
        b[2] = 2; b[12] = width; b[14] = height; b[16] = 32; b[17] = 8;
        for (int n = 0; n < width * height * 4; ++n) b[18+n] = (n * 73) & 255;
        std::memcpy(b.data() + 18 + width * height * 4 + 8, "TRUEVISION-XFILE.", 18);
        Emit(t, file);
        Emit(t, file, 4);
        for (int index : {0, 1, 2, 3, 8, 12, 14, 16, 17, 18 + width * height * 4}) {
            Texture changed = t;
            changed.payload[index] ^= 0x20;
            Emit(changed, file);
        }
        b.resize(b.size() - 26);
        Emit(t, file);
        b.pop_back();
        Emit(t, file);
    }
}

int main(int argc, char** argv) {
    assert(argc >= 4);
    std::vector<Texture> textures;
    for (int i = 3; i < argc; ++i) textures.emplace_back(Load(argv[i]));
    auto* file = std::fopen(argv[1], "wb");
    assert(file);
    for (auto& texture : textures) Emit(texture, file, 4096, true);
    Variants(file);
    assert(!std::fclose(file));
    const int loops = std::atoi(argv[2]);
    if (!loops) return 0;
    for (int i = -3; i < loops; ++i) {
        auto start = std::clock();
        for (auto& t : textures) {
            Image image;
            assert(DecodeOne(t, image));
        }
        if (i >= 0) std::printf("%.3f\n", 1e6*(std::clock()-start)/CLOCKS_PER_SEC);
    }
}
