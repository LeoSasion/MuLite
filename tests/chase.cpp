// Run the real attack queue, not a synthetic call to the movement encoder.
// A local chase must be announced before the eventual zero-step stop packet.
#include "stdafx.h"
#include "game/terrain/TowerGrid.h"
#include "assets/data/ContentCatalog.h"
#include "game/npc/NpcSpawnTable.h"
#include "platform/ITimer.h"
#include <cassert>

namespace TowerGrid { Surface floor{}; }
alignas(ITEM) static BYTE machine[0x584]{};
static CHARACTER pool[2]{};
void* CharacterMachine = machine;
void* CharacterAttribute = machine;
char* Hero = reinterpret_cast<char*>(&pool[0]);
std::uintptr_t CharactersClient = reinterpret_cast<std::uintptr_t>(pool);
int DAT_00559ce8 = 1;
DWORD MouseUpdateTimeMax, MouseUpdateTime, TargetX, TargetY, ErrorMessage;
CContentCatalog gContentCatalog;
int CContentCatalog::GetItemBehavior(int type) const { return type; }
CNetwork gNetwork;
const BYTE CNetwork::XorKey[32]{};
void CNetwork::Send(const BYTE*, int) { assert(false); }
void Combat_UseWarriorSkill(intptr_t, intptr_t) { assert(false); }
void Combat_UseWizardSkill(intptr_t, intptr_t) { assert(false); }
float CreateAngle(float, float, float, float) { return 0.f; }
int DAT_00559c70, SendGetItem;
char DAT_07d78098;
DWORD DAT_07d7809c, ItemKey, MovementSkillTarget, g_dwLatestMagicTick;
extern "C" void DbgLogPublic(const char*) {}
int FindEmptySlot(int, const BYTE*, int, int) { return 0; }
GlobalTextTable GlobalText;
BYTE Items[1000 * GROUND_ITEM_STRIDE]{};
const NpcSpawn* NpcSpawn_Get(int) { return nullptr; }
BYTE OffsetInventoryItems[64 * sizeof(ITEM)]{};
namespace Platform { ITimer& GetTimer() { std::abort(); } }
float RequestTerrainHeight(float, float) { return 0.f; }
void SetPlayerAttack(CHARACTER*, int, int, int) {}
void SetPlayerMagic(CHARACTER*) {}
void SetPlayerStop(CHARACTER*) {}
_SkillAttrEntry SkillAttribute{};
int Terrain_GetTileIndex(unsigned x, unsigned y) { return x + 256*y; }
void UIChatLogWindow_AddText(const char*, const char*, int) {}
static int routes, stops, attacks;
void CNetwork::SendC1(const BYTE* msg, int len)
{
    const auto& hero = pool[0];
    assert(msg[0] == 0xc1 && msg[1] == len && msg[2] == 0x10);
    assert(msg[3] == hero.PositionX && msg[4] == hero.PositionY);
    assert((msg[5] & 15) + 1 == hero.PathNum);
    assert(len == 6 + hero.PathNum / 2);
    assert(!hero.Movement); // arm the walker only after sending
    ++routes;
}
int CNetwork::SendRaw(const char* msg, int len)
{
    if (msg[2] == 0x10) { assert(len == 6); ++stops; }
    else { assert(msg[2] == 0x15 && len == 7); ++attacks; }
    return 0;
}

static void setup(int skill, bool crossbow)
{
    auto& hero = pool[0];
    auto* gear = AsItem(machine + 536);
    gear[0].Type = crossbow ? 136 : -1;
    gear[1].Type = crossbow ? -1 : 128;
    hero = {};
    hero.Class = 10;
    hero.Object.Type = 390;
    hero.MovementType = skill ? 5 : 3;
    hero.PositionX = 200;
    hero.PositionY = 75;
    hero.Object.Position[0] = 20050;
    hero.Object.Position[1] = 7550;
    pool[1].Object.Position[0] = 21450;
    pool[1].Object.Position[1] = 7550;
    SkillAttribute.Raw[skill * 40 + 38] = 5;
    MovementSkillTarget = 1;
    DAT_07d7809c = skill;
    MouseUpdateTime = 100;
    routes = stops = attacks = ErrorMessage = 0;
}
static void act() { Action((intptr_t)Hero, (intptr_t)Hero); }

int main()
{
    auto& hero = pool[0];
    for (int skill : {0, 1, 19, 26, 51}) {
        for (bool crossbow : {false, true}) {
            setup(skill, crossbow);
            act();
            const int end = skill == 0 || skill == 19 ? 209 : 210;
            assert(hero.Movement && hero.PathNum == end - 200 + 1);
            assert(hero.PathX[hero.PathNum - 1] == end && hero.PathY[hero.PathNum - 1] == 75);
            assert(routes == 1 && !stops && !attacks && !MouseUpdateTime);
            if (!skill) {
                // Arrival invokes Action again at the last tile. Preserve the
                // existing zero-step position update followed by one attack.
                hero.PositionX = end;
                hero.Object.Position[0] = end * 100 + 50;
                hero.PathNum = hero.Movement = 0;
                act();
                assert(!hero.Movement && routes == 1 && stops == 1 && attacks == 1);
            }

            setup(skill, crossbow);
            ErrorMessage = MESSAGE_SERVER_LOST;
            act();
            assert(!hero.Movement && !hero.PathNum && !routes && !stops && !attacks);
            setup(skill, crossbow);
            reinterpret_cast<BYTE*>(&hero.Object)[0x78] |= 0x20;
            act();
            assert(!hero.Movement && !hero.PathNum && !routes && !stops && !attacks);
            setup(skill, crossbow);
            for (int x = 199; x <= 201; ++x)
                for (int y = 74; y <= 76; ++y)
                    TowerGrid::floor.wall[TowerGrid::Index(x,y)] = LiteMaps::Blocked;
            act();
            assert(!hero.Movement && !hero.PathNum && !routes && !stops && !attacks);
            TowerGrid::floor = {};
        }
    }
    puts("PASS queued ranged and skill approaches, stop before attack, no route while blocked or offline");
}
