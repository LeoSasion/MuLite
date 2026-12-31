// Exercise the real F3:04 handler, hero slot reuse, route planner and automatic
// movement. Only the clock, scene dependencies and outgoing packets are faked.
#include "stdafx.h"
#include "assets/data/ContentCatalog.h"
#include "game/core/HeroVitals.h"
#include "game/entity/GuestRole.h"
#include "game/path/AutoWalk.h"
#include "net/Protocol/GameServerProtocol.h"
#include "net/Recv/NetRecv.h"
#include "platform/ITimer.h"
#include "scenes/ObjectRegistry.h"
#include "combat_soak.h"
#include <cassert>
#include <cstdio>

namespace TowerGrid { Surface floor{}; }
static CHARACTER pool[400]{};
static BMD models[391]{};
alignas(4) static BYTE attributes[128]{};
std::uintptr_t CharactersClient = reinterpret_cast<std::uintptr_t>(pool);
std::uintptr_t Models = reinterpret_cast<std::uintptr_t>(models);
void* CharacterAttribute = attributes;
char* Hero;
int SceneFlag = MAIN_SCENE;
DWORD HeroIndex, TargetX, TargetY, MoveSceneFrame, EditFlag, ItemKey;
char DAT_083a4299;
DWORD MouseLButton, MouseLButtonPush, MouseLButtonPop, MouseRButton, MouseRButtonPush;
DWORD MouseUpdateTime, MouseUpdateTimeMax, MovementSkillTarget, DAT_07d7809c;
int SelectedCharacter, SelectedNpc, SelectedItem, Attacking, DAT_00559c70, DAT_00559ce8;
char Teleport, DAT_07d78098;
static int moves;
static DWORD now;

namespace Platform {
struct Clock final : ITimer {
    int64_t CounterFrequency() override { return 0; }
    bool ReadCounter(int64_t&) override { return false; }
    LocalDateTime LocalTime() override { return {}; }
    uint32_t Ticks() override { return now; }
    uint32_t MultimediaTicks() override { return now; }
    void SleepMilliseconds(uint32_t) override {}
    TimerStart Start() override { return {}; }
    double Wait(const TimerStart&, double) override { return 0; }
    void Shutdown() override {}
};
ITimer& GetTimer() { static Clock clock; return clock; }
}

bool AcceptHeroPosition(int map, int x, int y, bool same)
{
    return LiteMaps::AllowsArrival(map, x, y, Tower::CurrentId(), same);
}
void Combat_SendMovePathPacket(CHARACTER* c, const OBJECT*) { assert(c->PathNum); ++moves; }
extern "C" void DbgLogPublic(const char*) {}
void ClearItems() {}
void ClearCharacters(int key) { assert(key == g_HeroKey); }
void SetCharacterClass(CHARACTER*) {}
void SetPlayerStop(CHARACTER*) {}
float* CreateEffect(int, float*, float*, float*, float*, float*, float*, float*, byte) { return nullptr; }
float RequestTerrainHeight(float, float) { return 37.0f; }
int Terrain_GetTileIndex(unsigned x, unsigned y) { return x | (y << 8); }
void RenderSnapshots_NewCharacter(const void*) {}
void DeleteCloth(CHARACTER*, OBJECT*, PART_t*) {}
void operator_delete(void* p) { ::operator delete(p); }
void ReleaseCharacterVisuals(CHARACTER*);
CContentCatalog gContentCatalog;
void CContentCatalog::ClearEntityParts(const void*) {}
namespace PaladinCast { void Reset(CHARACTER*) {} }
namespace EntityName { void Clear(void*) {} }

static void revive(CombatSoak& soak)
{
    for (DWORD index : {0u, 399u}) {
        HeroIndex = index;
        auto& c = pool[index];
        Hero = reinterpret_cast<char*>(&c);
        for (int action : {0, 1, 2, 3, 5}) {
            soak.begin();
            c.PositionX = 180;
            c.PositionY = 30;
            c.Object.Position[0] = 18050;
            c.Object.Position[1] = 3050;
            assert(gAutoWalk.Start(230, 100));
            c.Dead = 1;
            c.MovementType = action;
            c.PathNum = c.PathCurrent = c.PathSubstep = c.JumpTime = 3;
            c.SkillStage = c.Skill = c.SkillSuccess = c.StormTime = c._unk390 = 1;
            c.CurrentSkill = 5;
            c.PK = 4;
            c.Appearance = GuestRole::Paladin;
            SelectedCharacter = SelectedNpc = SelectedItem = DAT_00559c70 = DAT_00559ce8 = 18;
            c.TargetCharacter = MovementSkillTarget = ItemKey = 18;
            Attacking = 2;
            DAT_07d7809c = 5;
            MouseUpdateTimeMax = 46;
            MouseUpdateTime = 1;
            DAT_07d78098 = MouseLButton = MouseLButtonPush = MouseLButtonPop = 1;
            DAT_083a4299 = 1;
            Teleport = MouseRButton = MouseRButtonPush = 1;
            Proto::PMSG_CHARACTER_REGEN_SEND packet{};
            packet.header = {0xc1, sizeof(packet), 0xf3, 0x04};
            packet.X = 205; packet.Y = 75; packet.Map = 4; packet.Dir = 2;
            packet.Life = 65000; packet.ViewCurHP = 80000;
            packet.Mana = packet.ViewCurMP = 230;
            packet.BP = packet.ViewCurBP = 54;
            const auto* msg = reinterpret_cast<const BYTE*>(&packet);
            Recv_Revival(msg, sizeof(packet) - 1);
            assert(gAutoWalk.IsActive() && c.Dead && c.MovementType == action);
            // Player_ProcessInput returns while dead, so AutoWalk::Tick never
            // gets the chance to cancel the route until the character is alive.
            now += 5000;
            moves = 0;
            Recv_Revival(msg, sizeof(packet));
            gAutoWalk.Tick();
            assert(!moves && !gAutoWalk.IsActive());
            assert(SceneObjects::HasBoneRange(&c, c.Object.BoneMatrices, 0, sizeof(vec34_t)));
            assert(!c.Dead && c.PositionX == 205 && c.PositionY == 75);
            assert(c.Object.Position[2] == 37 && TargetX == 205 && TargetY == 75);
            assert(!c.Movement && !c.MovementType && !c.PathSubstep && !c.PathNum && !c.PathCurrent);
            assert(!c.JumpTime && !c.StormTime && !c._unk390);
            assert(!c.Skill && !c.SkillStage && !c.SkillSuccess && c.TargetCharacter == -1);
            assert(c.CurrentSkill == 5 && c.Appearance == GuestRole::Paladin && c.PK == 4);
            assert(!DAT_07d78098 && !DAT_07d7809c && MovementSkillTarget == HeroIndex);
            assert(!DAT_083a4299 && !MouseLButton && !MouseLButtonPush && !MouseLButtonPop && !MouseRButton && !MouseRButtonPush);
            assert(!Teleport && MouseUpdateTime >= MouseUpdateTimeMax);
            assert(SelectedCharacter == -1 && SelectedNpc == -1 && SelectedItem == -1 && Attacking == -1);
            assert(DAT_00559c70 == -1 && DAT_00559ce8 == -1 && !ItemKey);
            assert(gHeroVitals.GetCurrent(VITAL_LIFE) == 80000 && gHeroVitals.GetCurrent(VITAL_MANA) == 230);
            assert(gAutoWalk.Start(208, 75));
            now += 200;
            gAutoWalk.Tick();
            assert(moves == 1 && TargetX == 208 && TargetY == 75);
            soak.end();
        }
        ReleaseCharacterVisuals(&c);
        assert(!c.Object.BoneMatrices && SceneObjects::Bones().empty());
    }
}

int main()
{
    Tower::ready = true;
    attributes[11] = GuestRole::ClassByte(GuestRole::Paladin);
    models[390].NumBones = 1;
    g_HeroKey = 300;
    CombatSoak soak("revival", 10);
    for (int round = 0; round < soak.rounds; ++round) revive(soak);
    soak.finish();
    std::printf("PASS F3:04 x %d, auto-walk canceled, new route accepted, stale actions and short frames\n",
                10 * soak.rounds);
}
