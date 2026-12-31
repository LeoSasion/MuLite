// Replay F3:04 against the real input, path, spawn and 32-bit vitals code.
// The graphics hooks and the socket side of the move sender are inert.
#include "stdafx.h"
#include "assets/data/ContentCatalog.h"
#include "app/config/UserSettings.h"
#include "game/core/HeroVitals.h"
#include "game/path/AutoWalk.h"
#include "net/Recv/NetRecv.h"
#include "platform/ITimer.h"
#include "game/terrain/TowerConfig.h"
#include "ui/hud/MiniMap.h"
#include "ui/UIState.h"
#include <cassert>

char DAT_083a4299;
DWORD MouseX = 372, MouseY = 234;
int MouseOnWindow;
CWindow gWindow;
int CWindow::GetRightShift() const { return 0; }
HRESULT PlayBuffer(int,const OBJECT*,BOOL) { return 0; }
void CUserSettings::SetMiniMap(int,int) {}
namespace UIState {
bool HasTextInput() { return false; }
bool HasRightPanel() { return false; }
void CaptureMouseForUI() {}
}
const TowerConfig& TowerSettings() {
    static const TowerConfig cfg{"LT1", true, MapMiniMap::FullMap, {}};
    return cfg;
}

namespace {
CHARACTER pool[400]{};
alignas(DWORD) BYTE stats[128]{};
alignas(DWORD) BYTE models[391 * BMD_STRIDE]{};
unsigned moves;
DWORD ticks;
}
namespace TowerGrid { Surface floor{}; }
int SceneFlag = MAIN_SCENE;
DWORD HeroIndex = 17, MoveSceneFrame, TargetX, TargetY, ItemKey, EditFlag;
DWORD MouseLButton, MouseLButtonPush, MouseLButtonPop, MouseRButton, MouseRButtonPush;
DWORD MouseUpdateTime, MouseUpdateTimeMax, DAT_07d7809c, MovementSkillTarget;
int SelectedCharacter, SelectedNpc, SelectedItem, Attacking, DAT_00559c70, DAT_00559ce8;
char Teleport, DAT_07d78098;
std::uintptr_t CharactersClient = reinterpret_cast<std::uintptr_t>(pool);
std::uintptr_t Models = reinterpret_cast<std::uintptr_t>(models);
char* Hero = reinterpret_cast<char*>(&pool[HeroIndex]);
void* CharacterAttribute = stats;
alignas(ITEM) BYTE OffsetInventoryItems[64 * sizeof(ITEM)]{};
CUserSettings gUserSettings;
DWORD EnableUse, HeroKey, LoadingWorld, DAT_07e11dc4, DAT_07e11dc8;
BYTE DAT_00559c6d;
char InventoryOpened;
static int acks, skills, returns;
void Item_ReturnPickedItem() { ++returns; }
extern "C" void CreateTeleportEnd(OBJECT*) { ++skills; }
CNetwork gNetwork;
void CNetwork::Send(const BYTE* msg, int len)
{
    assert(len == 4 && msg[0] == 0xc1 && msg[1] == 4 && msg[2] == 0xf3 && msg[3] == 0x12);
    ++acks;
}
void UIChatLogWindow_AddText(const char*, const char*, int) {}
CContentCatalog gContentCatalog;
void CContentCatalog::ClearEntityParts(const void*) {}
namespace EntityName { void Clear(void*) {} }
namespace PaladinCast { void Reset(CHARACTER*) {} }
void RenderSnapshots_NewCharacter(const void*) {}
void DeleteCloth(CHARACTER*, OBJECT*, PART_t*) {}
void SetCharacterClass(CHARACTER*) {}
void SetPlayerStop(CHARACTER*) {}
void operator_delete(void* ptr) { ::operator delete(ptr); }
extern "C" void DbgLogPublic(const char*) {}
void ClearItems() {}
void ClearCharacters(int) {}
float* CreateEffect(int, float*, float*, float*, float*, float*, float*, float*, byte) { return nullptr; }
int Terrain_GetTileIndex(unsigned x, unsigned y) { return x + y * 256; }
float RequestTerrainHeight(float, float) { return 0; }
bool AcceptHeroPosition(int map, int x, int y, bool same)
{
    return LiteMaps::AllowsArrival(map, x, y, Tower::CurrentId(), same);
}
void Combat_SendMovePathPacket(CHARACTER*, const OBJECT*) { ++moves; }
namespace Platform {
struct Clock : ITimer {
    uint32_t Ticks() override { return ticks; }
    int64_t CounterFrequency() override { return 0; }
    bool ReadCounter(int64_t&) override { return false; }
    LocalDateTime LocalTime() override { return {}; }
    uint32_t MultimediaTicks() override { return ticks; }
    void SleepMilliseconds(uint32_t) override {}
    TimerStart Start() override { return {}; }
    double Wait(const TimerStart&, double) override { return 0; }
    void Shutdown() override {}
};
ITimer& GetTimer() { static Clock clock; return clock; }
}

static void CheckMixedVitals()
{
    constexpr DWORD life = 90000, mana = 113000, ag = 105000;
    BYTE hp[12] = {0xc1, 12, 0x26, 0, 0xfd, 0xe8};
    BYTE mp[16] = {0xc1, 16, 0x27, 0, 0xfd, 0xe8, 0xfd, 0xe8};
    memcpy(hp + 8, &life, 4);
    memcpy(mp + 8, &mana, 4);
    memcpy(mp + 12, &ag, 4);
    for (bool maximum : {false, true}) {
        const auto read = [=](eHeroVital vital) {
            return maximum ? gHeroVitals.GetMax(vital) : gHeroVitals.GetCurrent(vital);
        };
        hp[3] = mp[3] = maximum ? 0xfe : 0xff;
        hp[1] = 12; mp[1] = 16;
        NetRecv_26(hp, 12, 0, 0, false);
        NetRecv_27(mp, 16, 0, 0, false);
        // An unchanged WORD clamp still denotes the last complete reading.
        hp[1] = 7; mp[1] = 8;
        NetRecv_26(hp, 7, 0, 0, false);
        NetRecv_27(mp, 8, 0, 0, false);
        assert(read(VITAL_LIFE) == life && read(VITAL_MANA) == mana && read(VITAL_AG) == ag);
        // Explicit, smaller values replace it, even without a HUD read between frames.
        hp[4] = mp[4] = mp[6] = 0;
        hp[5] = mp[5] = mp[7] = 1;
        NetRecv_26(hp, 7, 0, 0, false);
        NetRecv_27(mp, 8, 0, 0, false);
        hp[4] = mp[4] = mp[6] = 0xfd;
        hp[5] = mp[5] = mp[7] = 0xe8;
        NetRecv_26(hp, 7, 0, 0, false);
        NetRecv_27(mp, 8, 0, 0, false);
        for (auto vital : {VITAL_LIFE, VITAL_MANA, VITAL_AG}) assert(read(vital) == 65000);
    }
    gHeroVitals.Reset();
}

static void CheckVitalsAndBag()
{
    // 0x26/27 use big-endian WORDs plus optional little-endian DWORDs.
    alignas(DWORD) BYTE mana[16]{0xC1, 16, 0x27, 0xFE, 0xFD, 0xE8, 0xFD, 0xE8};
    const DWORD maxMana = 113000, maxBP = 105000;
    memcpy(mana + 8, &maxMana, 4);
    memcpy(mana + 12, &maxBP, 4);
    NetRecv_27(mana, sizeof(mana), 0, 0, false);
    mana[1] = 8;
    mana[3] = 0xFF;
    NetRecv_27(mana, 8, 0, 0, false);
    assert(gHeroVitals.GetCurrent(VITAL_MANA) == 65000 && gHeroVitals.GetMax(VITAL_MANA) == maxMana);
    assert(gHeroVitals.GetCurrent(VITAL_AG) == 65000 && gHeroVitals.GetMax(VITAL_AG) == maxBP);
    auto* grid = AsItem(OffsetInventoryItems);
    for (int slot : {12, 75}) {
        auto& item = grid[slot - 12];
        item.Type = 454;
        item.Key = 1;
        item.Durability = 2;
        mana[3] = BYTE(slot);
        NetRecv_27(mana, 8, 0, 0, false);
        assert(item.Type == 454 && item.Durability == 1);
        BYTE life[]{0xC1, 6, 0x26, BYTE(slot), 0, 0};
        NetRecv_26(life, sizeof(life), 0, 0, false);
        assert(item.Type == -1 && !item.Key && !item.Durability);
    }
    gHeroVitals.Reset();
    assert(gHeroVitals.GetMax(VITAL_MANA) == 65000 && gHeroVitals.GetMax(VITAL_AG) == 65000);
}

static void CheckHomeGate(CHARACTER& hero)
{
    hero.PositionX = 210; hero.PositionY = 75;
    hero.Object.Position[0] = 21050;
    hero.Object.Position[1] = 7550;
    assert(gAutoWalk.Start(228, 75));
    hero.Movement = hero.PathSubstep = hero.JumpTime = 1;
    hero.MovementType = 3;
    hero.PathNum = 5;
    hero.TargetCharacter = DAT_00559ce8 = 42;
    hero.CurrentSkill = 5;
    MouseLButtonPush = 0; // no user input after the server moves the hero
    BYTE gate[]{0xc1, 8, 0x1c, 42, MAP_LOST_TOWER, 202, 75, 2};
    NetRecv_1C(gate, 7, 0, 0, false);
    assert(gAutoWalk.IsActive() && hero.PathNum == 5 && !acks && !returns);
    const unsigned before = moves;
    NetRecv_1C(gate, sizeof(gate), 0, 0, false);
    ticks += 500;
    gAutoWalk.Tick();
    assert(moves == before && !gAutoWalk.IsActive());
    assert(acks == 1 && returns == 1 && !skills);
    assert(hero.PositionX == 202 && hero.PositionY == 75 && TargetX == 202 && TargetY == 75);
    assert(!hero.Movement && !hero.MovementType && !hero.JumpTime && !hero.PathNum);
    assert(hero.CurrentSkill == 5 && hero.TargetCharacter == -1 && DAT_00559ce8 == -1);
    assert(!MouseLButtonPush && MouseUpdateTimeMax == 6 && LoadingWorld == 30);
    assert(gAutoWalk.Start(204, 75));
    ticks += 500;
    gAutoWalk.Tick();
    assert(moves == before + 1);
    gAutoWalk.Cancel();
    gate[3] = 0;
    Teleport = 1;
    NetRecv_1C(gate, sizeof(gate), 0, 0, false);
    assert(!Teleport && acks == 1 && returns == 2 && skills == 1);
}

int main()
{
    CheckVitalsAndBag();
    CheckMixedVitals();
    Tower::ready = true;
    auto& hero = pool[HeroIndex];
    gMiniMap.Toggle();
    assert(gMiniMap.IsOpen());
    Proto::PMSG_CHARACTER_REGEN_SEND msg{};
    msg.X = 202; msg.Y = 75; msg.Map = MAP_LOST_TOWER;
    msg.Experience = 0xf2345678;
    msg.Life = 65000; msg.ViewCurHP = 91000;
    msg.Mana = msg.ViewCurMP = 80;
    msg.BP = msg.ViewCurBP = 45;
    const auto* packet = reinterpret_cast<const BYTE*>(&msg);
    for (int action : {0, 1, 2, 3, 5}) { // move, loot, NPC, attack, skill
        hero.Object.Position[0] = 20250;
        hero.Object.Position[1] = 7550;
        assert(gAutoWalk.Start(214, 75));
        hero.Dead = hero.Movement = hero.PathCurrent = hero.PathSubstep = hero.JumpTime = 1;
        hero.PathNum = 4;
        hero.MovementType = action;
        hero.TargetCharacter = 77;
        hero.Skill = 47;
        hero.SkillStage = 1;
        TargetX = 214; TargetY = 73;
        SelectedCharacter = SelectedNpc = SelectedItem = DAT_00559ce8 = DAT_00559c70 = 77;
        MovementSkillTarget = ItemKey = 77;
        MouseLButton = MouseLButtonPush = MouseLButtonPop = MouseRButton = MouseRButtonPush = 1;
        DAT_07d78098 = DAT_07d7809c = Attacking = 1;
        MouseUpdateTimeMax = 32;
        DAT_083a4299 = 1; // map double click not yet dispatched by UpdateWindowsMouse
        Recv_Revival(packet, sizeof(msg) - 1);
        assert(DAT_083a4299);
        assert(hero.Dead && hero.PathNum == 4 && gAutoWalk.IsActive());
        Recv_Revival(packet, sizeof(msg));
        assert(!gAutoWalk.IsActive());
        gMiniMap.UpdateMouse();
        assert(!gAutoWalk.IsActive() && !DAT_083a4299);
        const auto before = moves;
        ticks += 500;
        gAutoWalk.Tick();
        assert(moves == before && !gAutoWalk.IsActive());
        assert(!hero.Dead && !hero.PathNum && !hero.PathCurrent && !hero.PathSubstep);
        assert(!hero.Movement && !hero.MovementType && !hero.JumpTime);
        assert(!hero.Skill && !hero.SkillStage && hero.TargetCharacter == -1);
        assert(!MouseLButton && !MouseLButtonPush && !MouseLButtonPop && !MouseRButton && !MouseRButtonPush);
        assert(SelectedCharacter == -1 && SelectedNpc == -1 && SelectedItem == -1 && Attacking == -1);
        assert(DAT_00559c70 == -1 && DAT_00559ce8 == -1 && !DAT_07d78098 && !DAT_07d7809c);
        assert(MovementSkillTarget == HeroIndex && !ItemKey && !MouseUpdateTimeMax);
        assert(TargetX == msg.X && TargetY == msg.Y && hero.PositionX == msg.X && hero.PositionY == msg.Y);
        assert(gHeroVitals.GetCurrent(VITAL_LIFE) == 91000 && gHeroVitals.GetCurrent(VITAL_MANA) == 80);
        DWORD experience;
        memcpy(&experience, stats + 16, sizeof(experience));
        assert(experience == msg.Experience);
        DAT_083a4299 = 1;
        gMiniMap.UpdateMouse();
        assert(gAutoWalk.IsActive());
        ticks += 500;
        gAutoWalk.Tick();
        assert(moves == before + 1);
    }
    CheckHomeGate(hero);
    ReleaseCharacterVisuals(&hero);
    puts("PASS 0x26/27 inventory and vitals, F3:04 reset for movement, pickup, NPC, attack and skill, stale and fresh map double clicks, wide stats and 0x1C home gate");
}
