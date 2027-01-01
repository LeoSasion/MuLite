#include "stdafx.h"
#include "net/Recv/NetRecv.h"
#include "net/Protocol/GameServerProtocol.h"
#include "platform/IFileSystem.h"
#include "platform/IWindow.h"
#include "game/terrain/TowerFloor.h"
#include "game/terrain/TowerGrid.h"
#include "ui/chat/ChatTypes.h"
#include "game/core/FrameLimiter.h"
#include "game/item/ArenaJewels.h"
#include <cassert>

#include "net/Network.h"
#include "game/entity/EntityName.h"
#include <cstring>
#include <fstream>
#include <iterator>

namespace {
CHARACTER pool[400]{};
alignas(DWORD) BYTE stats[128]{};
int opens, errors, closed, resets, released, models, props, textures, spawns, commands, elapsed;
const char* source;
}

std::uintptr_t CharactersClient = reinterpret_cast<std::uintptr_t>(pool);
void* CharacterAttribute = stats;
char* Hero;
DWORD HeroIndex, HeroKey, EnableUse, CurrentProtocolState, ActiveTerrain;
char DAT_0055a7c4, DAT_083a410c, LockInputStatus;
int g_WorldLoading;
CHAT ChatBubbles[ChatBubbleCount]{};
OBJECT Effects[kEffectPoolSize]{}, Planes[100]{};
JOINT Joints[kJointPoolSize]{};
PARTICLE Particles[kParticlePoolSize]{};
short _DAT_0838b60a;
DWORD _DAT_0838b614, _DAT_0838b710;
float FloatZero;
CNetwork gNetwork;
CWindow gWindow;
CFrameLimiter gFrameLimiter;
CFrameLimiter::~CFrameLimiter() = default;
void CFrameLimiter::DiscardElapsed() { ++elapsed; }
void CNetwork::ResetCharacterData() { ++resets; }
void CWindow::RequestCloseApplication() { ++closed; }
void ReleaseCharacterVisuals(CHARACTER*) { ++released; }
void Player_ResetCommands(CHARACTER&) { ++commands; }
void DeleteObjects() { assert(!Tower::ready && g_WorldLoading == 1); }
void DeleteNpcs() {}
void ClearItems() {}
void ClearCharacters(int) {}
void RenderFxSnapshots_Reset() {}
void OpenWorldModels() { assert(!Tower::ready && g_WorldLoading == 1); ++models; }
void* CreateObject(int, float*, float*, float) {
    assert(!Tower::ready && g_WorldLoading == 1);
    ++props;
    return &pool[0];
}
int OpenJPG(const char*, int, int, int, int, char) {
    assert(!Tower::ready && g_WorldLoading == 1 && props == 921 * models);
    ++textures;
    return 1;
}
void CreateCharacterPointer(unsigned char*, int, int x, int y, float) {
    assert(Tower::ready && g_WorldLoading == 0 && textures == models * 8 && ActiveTerrain);
    assert(x == 202 && y == 75);
    ++spawns;
}
extern "C" void HeroEquipWatchdog(CHARACTER*) {}
namespace EntityName {
const char* Selected() { return ""; }
void Set(void*, const char*) {}
void Set(void*, const char*, std::size_t) {}
}

namespace Platform {
struct Files final : IFileSystem {
    FILE* Open(const char* path, const char* mode) override {
        assert(std::strcmp(path, "Data/World5/Floor1.mlt") == 0);
        ++opens;
        return source ? std::fopen(source, mode) : nullptr;
    }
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

struct Window final : IWindow {
    void ServiceLoadingEvents(unsigned) override { std::abort(); }
    void ShowError(const char*, const char*, bool, bool) override { ++errors; }
    bool Create(const WindowSettings&) override { std::abort(); }
    bool IsCreated() const override { std::abort(); }
    void ChangeMode(const WindowSettings&) override { std::abort(); }
    void RestoreDisplay() override { std::abort(); }
    void SetTitle(const char*) override { std::abort(); }
    void ShowAndFocus() override { std::abort(); }
    void QuitLoop() override { std::abort(); }
    void CloseWindow() override { std::abort(); }
    void RequestCloseApplication() override { std::abort(); }
};
IWindow& GetWindow() { static Window window; return window; }
}

int main(int argc, char** argv) {
    assert(argc == 2);
    std::ifstream input(argv[1], std::ios::binary);
    std::vector<char> bytes(std::istreambuf_iterator<char>{input}, {});
    assert(bytes.size() == 129156);
    std::ofstream("broken.mlt", std::ios::binary).write(bytes.data(), bytes.size()-1);
    // The packet dispatcher has already validated the F3/03 frame and coordinates.
    alignas(DWORD) Proto::PMSG_CHARACTER_INFO_SEND msg{};
    auto* packet = reinterpret_cast<BYTE*>(&msg);
    packet[4] = 202; packet[5] = 75; packet[6] = MAP_LOST_TOWER; packet[7] = 3;
    for (int round = 0; round < 2; ++round) {
        auto* old = Hero;
        stats[16] = 79;
        CurrentProtocolState = 37;
        EnableUse = 7;
        ArenaJewels::pending.slot = 8;
        for (int bad = 0; bad < 2; ++bad) {
            source = bad ? "broken.mlt" : nullptr;
            assert(!Recv_JoinMapServer(packet, 0));
            assert(Tower::ready == bool(round) && Hero == old && stats[16] == 79);
            assert(EnableUse == 7 && ArenaJewels::pending.slot == 8 && CurrentProtocolState == 37);
            assert(resets == round && released == 400*round && models == round && spawns == round);
            assert(closed == round*2 + bad + 1 && errors == closed && g_WorldLoading == 0);
        }
        source = argv[1];
        assert(Recv_JoinMapServer(packet, round));
        assert(Hero && Tower::ready && CurrentProtocolState == 61 && !EnableUse);
        assert(ArenaJewels::pending.slot == -1 && !stats[16] && !g_WorldLoading);
        assert(commands == round+1 && spawns == commands && elapsed == commands && resets == commands);
        assert(released == 400*commands && opens == 3*commands);
    }
    std::puts("PASS failed and successful first entry and guest replacement, 921 props before hero creation");
}
