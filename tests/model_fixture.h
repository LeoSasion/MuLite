#pragma once
#include "platform/IFileSystem.h"
#include "globals.h"

// globals.cpp holds two inventory pointers even in a headless build.
extern "C" { BYTE OffsetInventoryItems[64 * 0x44]{}; }
namespace Platform {
class Files final : public IFileSystem {
    FILE* Open(const char* path, const char* mode) override { return std::fopen(path, mode); }
    bool SetWorkingDirectory(const char*) override { std::abort(); }
    uint32_t WorkingDirectory(uint32_t, char*) override { std::abort(); }
    bool EnsureDirectory(const char*) override { std::abort(); }
    bool Exists(const char*) override { std::abort(); }
    int FindLayer(const char*, int) override { std::abort(); }
    void WalkFiles(const char*, const std::function<bool(const std::string&)>&) override { std::abort(); }
    uint32_t ExecutablePath(char*, uint32_t) override { std::abort(); }
    uint32_t ReadIniString(const char*, const char*, const char*, char*, uint32_t, const char*) override { std::abort(); }
    uint32_t ReadIniSection(const char*, char*, uint32_t, const char*) override { std::abort(); }
    bool WriteIniString(const char*, const char*, const char*, const char*) override { std::abort(); }
};
IFileSystem& GetFileSystem() { static Files files; return files; }
}
extern "C" void DbgLogPublic(const char*) { std::abort(); }
void __cdecl UnloadImage(int) { std::abort(); }
namespace MeshTopology { void Forget(const void*) {} }
static void writeData(const void* data, std::size_t bytes) {
    if (std::fwrite(data, 1, bytes, stdout) != bytes) std::abort();
}
