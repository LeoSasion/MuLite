#include <emscripten.h>
#include <array>
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>
#include "before.inc"
#include "after.inc"

using Paths = std::vector<std::string>;
using Bytes = std::vector<unsigned char>;

static Bytes readFile(Platform::IFileSystem& files, const std::string& name, bool exists) {
    FILE* file = files.Open(name.c_str(), "rb");
    assert(bool(file) == exists);
    Bytes out;
    if (file) {
        unsigned char block[4096];
        while (auto n = std::fread(block, 1, sizeof block, file)) out.insert(out.end(), block, block + n);
        assert(!std::ferror(file) && !std::fclose(file));
    }
    return out;
}

EM_JS(double, micros, (), {
    const t = process.cpuUsage();
    return t.user + t.system;
});

static void compare(const char* group, const Paths& paths, bool exists) {
    Platform::IFileSystem* variants[] = {&Platform::before::GetFileSystem(), &Platform::after::GetFileSystem()};
    size_t bytes = 0;
    for (const auto& path : paths) {
        auto old = readFile(*variants[0], path, exists);
        auto now = readFile(*variants[1], path, exists);
        assert(old == now);
        bytes += now.size();
    }
    std::printf("%s: %zu paths, %zu matching bytes\n", group, paths.size(), bytes);
    auto replay = [&](int version) {
        Platform::before::directories.clear();
        Platform::after::directories.clear();
        for (const auto& path : paths) {
            FILE* file = variants[version]->Open(path.c_str(), "rb");
            assert(bool(file) == exists);
            if (file) assert(!std::fclose(file));
        }
    };
    constexpr int pairs = 30;
    std::array<double, pairs> samples[2], change;
    for (int i = -6; i < pairs; ++i) for (int j = 0; j != 2; ++j) {
        int v = i % 2 ? 1 - j : j;
        const double t = micros();
        replay(v);
        if (i >= 0) samples[v][i] = (micros() - t) / 1000.;
    }
    auto median = [](auto values) {
        std::sort(values.begin(), values.end());
        return (values[pairs/2 - 1] + values[pairs/2]) * .5;
    };
    for (int i = 0; i < pairs; ++i) change[i] = 100. * (samples[1][i] / samples[0][i] - 1.);
    std::printf("  median open/close CPU %.2f -> %.2f ms, paired %+.1f%%\n",
                median(samples[0]), median(samples[1]), median(change));
    for (int v : {0, 1}) {
        EM_ASM({
            const s = Module['counts'] = ({stat:0, failed:0, open:0, misses:0});
            const stat = FS.stat; const open = FS.open;
            FS.stat = function(...a) { ++s.stat; try { return stat.apply(this, a); } catch(e) { ++s.failed; throw e; } };
            FS.open = function(...a) { ++s.open; try { return open.apply(this, a); } catch(e) { ++s.misses; throw e; } };
            Module['restore'] = () => { FS.stat = stat; FS.open = open; };
        });
        replay(v);
        EM_ASM({
            Module['restore']();
            console.log($0 ? "  after " : "  before", Module['counts']);
        }, v);
    }
}

int main() {
    Platform::ContentLayers::Init();
    Paths boot, missing, noParent;
    std::ifstream file("/paths.txt");
    for (std::string name; std::getline(file, name); ) {
        if (!name.empty() && name.back() == '\r') name.pop_back();
        assert(name.compare(0, 4, "Data") == 0 && (name.at(4) == '/' || name.at(4) == '\\'));
        assert(name.find("..") == std::string::npos);
        boot.push_back(name);
        if (boot.size() <= 160) {
            missing.push_back(name + ".missing");
            noParent.push_back("Data/nosuchfolder/" + name.substr(5));
        }
    }
    assert(boot.size() == 888);
    compare("startup", boot, true);
    compare("missing leaf", missing, false);
    compare("missing parent", noParent, false);
}
