#include "platform/ContentLayers.h"
#include "platform/IFileSystem.h"
#include <emscripten.h>
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
namespace fs = std::filesystem;

static void create(const fs::path& name, const char* text) {
    fs::create_directories(name.parent_path());
    std::ofstream file(name);
    assert(file << text);
}

static void check(const char* path, const char* expected) {
    auto& files = Platform::GetFileSystem();
    FILE* file = files.Open(path, "rb");
    if (!expected) {
        assert(!file);
        return;
    }
    assert(file);
    char data[64]{};
    const auto n = std::fread(data, 1, sizeof data, file);
    assert(std::string(data, n) == expected);
    assert(!std::fclose(file));
}

int main() {
    create("Content/alias.toml", "[alias]\nVirtual=Tree/Top\n[shared]\nTree/Top/Copy=Tree/Top/Name\n");
    create("Content/Tree/Top/Name", "upper parent");
    create("Content/Tree/top/Name", "lower parent");
    create("Content/Tree/Top/Mixed", "upper leaf");
    create("Content/Tree/Top/mixed", "lower leaf");
    create("Content/Tree/Sibling", "target sibling");
    create("Content/Sibling", "lexical sibling");
    fs::create_directory_symlink("Tree/Top", "Content/Link");
    fs::create_directory_symlink("Tree/top", "Content/link");
    fs::create_directory_symlink("missing", "Content/Broken");
    create("Content/Blocked/Child/File", "unreachable");
    fs::create_directory_symlink("Blocked/Child", "Content/Restricted");
    Platform::ContentLayers::Init();
    auto& files = Platform::GetFileSystem();

    EM_ASM({
        const stat = FS.stat;
        Module['stats'] = 0;
        FS.stat = function(...args) { ++Module['stats']; return stat.apply(this, args); };
    });
    check("Data/Tree/Top/Name", "upper parent");
    const int stats = EM_ASM_INT({ return Module['stats']; });
    assert(stats > 0 && stats <= 2);
    check("Data/Tree/top/Name", "lower parent");
    check("Data/Tree/TOP/Name", nullptr);
    check("Data/Tree/Top/Mixed", "upper leaf");
    check("Data/Tree/Top/mixed", "lower leaf");
    check("Data/Tree/Top/MIXED", nullptr);
    check("Data/Tree/Top/Missing", nullptr);
    check("Data/Virtual/Copy", "upper parent");
    check("Content/Link/name", "upper parent");
    check("Content/link/name", "lower parent");
    check("Content/Link/../Sibling", "lexical sibling");
    EM_ASM({
        Module['permissionMode'] = FS.ignorePermissions;
        FS.ignorePermissions = false;
        Module['blockedMode'] = FS.stat('/Content/Blocked').mode & 511;
        FS.chmod('/Content/Blocked', 0);
    });
    check("Content/Blocked/Child/File", nullptr);
    check("Content/Restricted/File", nullptr);
    EM_ASM({
        FS.chmod('/Content/Blocked', Module['blockedMode']);
        FS.ignorePermissions = Module['permissionMode'];
    });
    check("Content/Restricted/File", "unreachable");
    // Warm the Content index and exercise the same lookups in fallback mode.
    check("Content/Broken/Name", nullptr);
    check("Content/NoSuchDirectory/File", nullptr);
    check("Data\\tree\\Top\\NAME", "upper parent");
    check("Content/LINK/Name", nullptr);
    check("Content/Link/name", "upper parent");
    check("Content/link/name", "lower parent");
    check("Data/Tree/TOP/Name", nullptr);
    assert(!files.Exists("Content/Tree/TOP/Name"));
    assert(files.Exists("Content/Tree/Top/name"));
    assert(!files.Open("Content/Tree/Top/MIXED", "wb"));
    FILE* created = files.Open("Content/Tree/Top/New", "wb");
    assert(created && std::fputs("written", created) >= 0 && !std::fclose(created));
    check("Content/Tree/Top/New", "written");
    // Force a timestamp change independent of the MEMFS clock resolution.
    EM_ASM({ FS.utime('/Content/Tree/Top', 1000, 1000); });
    check("Content/Tree/Top/new", "written");

    create("Packs/One/Virtual/Copy", "pack");
    create("Servers/Local/Virtual/Copy", "server");
    Platform::ContentLayers::Init();
    check("Data/Virtual/Copy", "pack");
    Platform::ContentLayers::SetServer("Local");
    check("Data/Virtual/Copy", "server");
    assert(files.FindLayer("Data/Virtual/Copy", 2) == 0);
    Platform::ContentLayers::SetServer("");
    check("Data/Virtual/Copy", "pack");
    std::printf("Web asset lookup passed (%d stat calls for an exact nested path)\n", stats);
}
