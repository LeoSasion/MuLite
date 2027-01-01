// Use the same input file for both loaders. No game assets needed for the corpus.
#include "game/terrain/LiteMaps.h"
#define TowerFloor Before
#include "before.h"
#undef TowerFloor
#include "game/terrain/TowerFloor.h"
#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iterator>
#include <limits>
#include <random>

namespace {
using namespace TowerFloor;
using Bytes = std::vector<Byte>;

Bytes Fixture(int n) {
    Bytes b(Start + 30 * n);
    std::memcpy(b.data(), "MLT1", 4);
    b[CountOffset] = Byte(n);
    b[CountOffset+1] = Byte(n >> 8);
    for (int i = 0; i < TileCount; ++i) {
        Tile tile{0, 255, 0, LiteMaps::Blocked, Byte(i), {Byte(i*7), Byte(i*3), Byte(i*5)}};
        std::memcpy(b.data() + 4 + sizeof(Tile)*i, &tile, sizeof(Tile));
    }
    for (int i = 0; i < n; ++i) {
        float values[]{15001.f + i%7000, 400.f + i%10000, 20.f, 0.f, 90.f, 33.f, 1.7f};
        b[Start + i*30] = Byte(i % 160);
        std::memcpy(b.data() + Start + 30*i + 2, values, sizeof(values));
    }
    return b;
}

std::FILE* Write(const Bytes& b) {
    auto* fp = std::fopen("test.mlt", "w+b");
    assert(fp && std::fwrite(b.data(), 1, b.size(), fp) == b.size());
    return fp;
}

void Equal(const Before::Data& before, const Data& current) {
    static_assert(sizeof(Object) == 32 && sizeof(Object) == sizeof(Before::Object));
    assert(current.objects.size() == before.objects.size() && current.tiles.size() == before.tiles.size());
    assert(!std::memcmp(before.tiles.data(), current.tiles.data(), current.tiles.size()*sizeof(Tile)));
    assert(!std::memcmp(before.objects.data(), current.objects.data(), current.objects.size()*sizeof(Object)));
}

int cases;
void Check(const Bytes& b, int expected = -1) {
    auto* fp = Write(b);
    Before::Data before;
    Data current;
    current.tiles.resize(1);
    current.tiles.front().height = 77;
    current.objects.resize(2);
    current.objects.back().type = 123;
    bool ok = Before::Read(fp, before);
    if (expected >= 0) assert(ok == bool(expected));
    auto verify = [&] {
        if (ok) Equal(before, current);
        else {
            assert(current.tiles.size() == 1 && current.tiles.front().height == 77);
            assert(current.objects.size() == 2 && current.objects.back().type == 123);
        }
    };
    assert(Read(fp, current) == ok);
    std::fclose(fp);
    verify();
    assert(Parse(b.data(), b.size(), current) == ok);
    verify();
    ++cases;
}

template<typename T>
double Measure(std::FILE* fp, bool (*read)(std::FILE*, T&)) {
    volatile int checksum = 0;
    constexpr int loops = 300;
    const auto start = std::clock();
    for (int i = 0; i < loops; ++i) {
        T data;
        assert(read(fp, data));
        checksum += int(data.objects.size()) + data.tiles[i%TileCount].height;
    }
    return 1.e6 * (std::clock() - start) / CLOCKS_PER_SEC / loops;
}

void Bench(const Bytes& bytes, int pairs) {
    auto* fp = Write(bytes);
    for (int i = -2; i < pairs; ++i) {
        double a, b;
        if (i%2) a = Measure(fp, Before::Read);
        b = Measure(fp, Read);
        if (!(i%2)) a = Measure(fp, Before::Read);
        if (i >= 0) std::printf("%d %.3f %.3f\n", i, a, b);
    }
    std::fclose(fp);
}
}

int main(int argc, char** argv) {
    assert(argc == 3);
    for (int n : {0, 1, 127, 128, 129, 921, 1024, 32767, 32768})
        Check(Fixture(n), n > 0 && n <= 32767);
    auto a = Fixture(921);
    for (auto offset : {std::size_t(0), std::size_t(4), CountOffset, Start + 128*30}) {
        auto b = a;
        b[offset] = 255;
        Check(b, 0);
    }
    auto nan = std::numeric_limits<float>::quiet_NaN();
    auto invalid = a;
    std::memcpy(invalid.data() + invalid.size() - sizeof(nan), &nan, sizeof(nan));
    Check(invalid, 0);
    std::mt19937 random(890);
    for (int j = 0; j < 600; ++j) {
        auto b = a;
        if (j%13 == 0) b.resize(1 + random() % (b.size() - 1));
        else if (j%13 == 1) b.push_back(90);
        else for (int k = 0; k <= j%4; ++k) b[random()%b.size()] = Byte(random());
        Check(b);
    }
    std::printf("PASS %d MLT1 inputs, tile grid, objects and rejection without partial state\n", cases);
    if (std::strcmp(argv[1], "-")) {
        std::ifstream file(argv[1], std::ios::binary);
        assert(file);
        a.assign(std::istreambuf_iterator<char>(file), {});
        Check(a, 1);
        std::printf("PASS installed MLT1, %zu bytes, %zu objects\n", a.size(), (a.size()-Start)/30);
    }
    const int pairs = std::atoi(argv[2]);
    if (pairs > 0) Bench(a, pairs);
}
