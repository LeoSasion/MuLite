// Check C1:10 before transmission, with the same route interpretation as CGMoveRecv.
#include "stdafx.h"
#include "assets/data/ContentCatalog.h"
#include "game/terrain/TowerGrid.h"
#include <cassert>

namespace TowerGrid { Surface floor{}; }
DWORD ErrorMessage = 0, MouseUpdateTimeMax = 0;
CNetwork gNetwork;
CContentCatalog gContentCatalog;
int CContentCatalog::GetItemBehavior(int type) const { return type; }
alignas(ITEM) static BYTE machine[0x584]{};
void* CharacterMachine = machine;
static CHARACTER hero{};
static int sent, updates;
float CreateAngle(float, float, float, float) { return 0.f; }
float TurnAngle2(float, float to, float) { return to; }

void CNetwork::SendC1(const BYTE* msg, int len)
{
    const int start = hero.PathCurrent;
    if (start) ++updates;
    else ++sent;
    assert(msg[0] == 0xC1 && msg[1] == len && msg[2] == 0x10 && len <= 13);
    const BYTE* path = msg + 5;
    if (!start) assert((path[0] >> 4) == 3); // east from previous target (199,75) to path origin
    const int steps = path[0] & 15;
    assert(steps + 1 + start == hero.PathNum && len == 6 + (steps + 1) / 2);
    int x = msg[3], y = msg[4];
    assert(x == hero.PathX[start] && y == hero.PathY[start]);
    constexpr int dx[] = {-1,0,1,1,1,0,-1,-1}, dy[] = {-1,-1,-1,0,1,1,1,0};
    if (start) {
        const int facing = path[0] >> 4;
        assert(facing < 8 && hero.Movement && start == (hero.PathNum - 1) / 2);
        assert(x - hero.PathX[start - 1] == dx[facing] && y - hero.PathY[start - 1] == dy[facing]);
    }
    for (int n = 1; n <= steps; ++n) {
        const BYTE pair = path[(n + 1) / 2];
        const int direction = n % 2 ? pair >> 4 : pair & 15;
        assert(direction < 8);
        x += dx[direction];
        y += dy[direction];
        assert(x == hero.PathX[start+n] && y == hero.PathY[start+n]);
        assert(TowerGrid::WallAt(x, y) == 0);
    }
}

// Drive the real waypoint/substep transition. Only a completed midpoint can
// refresh, even when multiple frames are spent at the same waypoint.
static void finishPath(int action, bool expect, bool wrongTile = false)
{
    const auto saved = hero;
    const auto cooldown = MouseUpdateTimeMax;
    hero.MovementType = action;
    updates = 0;
    for (int i = 1; i < saved.PathNum; ++i) {
        hero.PositionX = hero.PathX[i] + int(wrongTile);
        hero.PositionY = hero.PathY[i];
        hero.PathSubstep = 3;
        hero.Object.Position[0] = hero.PathX[i] * 100 + 50;
        hero.Object.Position[1] = hero.PathY[i] * 100 + 50;
        const bool arrived = Combat_AdvanceHeroPath(&hero);
        assert(arrived == (i + 1 == saved.PathNum));
        assert(hero.PathCurrent == i && hero.PathNum == saved.PathNum);
        if (!arrived) {
            assert(!Combat_AdvanceHeroPath(&hero));
            assert(hero.PathCurrent == i);
        }
    }
    const bool refresh = expect && saved.PathNum > 9;
    assert(updates == int(refresh) && MouseUpdateTimeMax == cooldown);
    assert(!memcmp(hero.PathX, saved.PathX, sizeof(hero.PathX)));
    assert(!memcmp(hero.PathY, saved.PathY, sizeof(hero.PathY)));
    hero = saved;
    ErrorMessage = 0;
}

int main()
{
    auto* gear = AsItem(machine + 536);
    gear[0].Type = -1;
    gear[1].Type = 133;
    gear[1].Durability = 20;
    for (int steps = 1; steps <= 14; ++steps) {
        for (int dx = -1; dx <= 1; ++dx)
            for (int dy = -1; dy <= 1; ++dy) {
                if (!dx && !dy) continue;
                hero = {};
                hero.Class = 10;
                hero.Run = 40;
                hero.TargetX = 199; hero.TargetY = 75;
                const int x = 200 + dx * steps, y = 75 + dy * steps;
                assert(Path_FindRoute(200, 75, x, y, FieldAddress(reinterpret_cast<BYTE*>(&hero), &hero.PathCurrent), 0.f));
                assert(hero.PathNum == steps + 1);
                assert(hero.PathX[steps] == x && hero.PathY[steps] == y);
                Combat_SendMovePathPacket(&hero, &hero.Object);
                assert(hero.Movement == 1);
                for (int action : {0, 1, 2, 3, 5}) finishPath(action, action == 3);
            }
    }
    assert(sent == 14 * 8);
    // A bend around a wall must retain the order of the two directions in a byte.
    TowerGrid::floor.wall[TowerGrid::Index(204, 75)] = LiteMaps::Blocked;
    assert(Path_FindRoute(200, 75, 214, 75, FieldAddress(reinterpret_cast<BYTE*>(&hero), &hero.PathCurrent), 0.f));
    assert(hero.PathNum == 15 && hero.PathX[14] == 214 && hero.PathY[14] == 75);
    Combat_SendMovePathPacket(&hero, &hero.Object);
    assert(sent == 14 * 8 + 1);
    finishPath(3, true);
    finishPath(3, false, true);
    hero.Run = 39;
    finishPath(3, false);
    hero.Run = 40;
    hero.SafeZone = 1;
    finishPath(3, false);
    hero.SafeZone = 0;
    hero.Dead = 1;
    finishPath(3, false);
    hero.Dead = 0;
    gear[1].Durability = 0;
    finishPath(3, false);
    gear[1].Durability = 20;
    gear[0].Type = 0;
    finishPath(3, false);
    gear[0].Type = -1;
    hero.Class = 9;
    finishPath(3, false);
    hero.Class = 10;
    gear[1].Type = -1;
    gear[0].Type = 0;
    finishPath(3, false);
    gear[0].Type = 141;
    gear[0].Durability = 20;
    finishPath(3, true);
    ErrorMessage = MESSAGE_SERVER_LOST;
    finishPath(3, false);
    reinterpret_cast<BYTE*>(&hero.Object)[0x78] |= 0x20;
    finishPath(3, false);
    reinterpret_cast<BYTE*>(&hero.Object)[0x78] &= ~0x20;
    hero.Movement = hero.PathNum = 0;
    Combat_SendMovePathPacket(&hero, &hero.Object);
    hero.PathNum = 16;
    Combat_SendMovePathPacket(&hero, &hero.Object);
    hero.PathNum = 2;
    reinterpret_cast<BYTE*>(&hero.Object)[0x78] |= 0x20;
    Combat_SendMovePathPacket(&hero, &hero.Object);
    reinterpret_cast<BYTE*>(&hero.Object)[0x78] &= ~0x20;
    ErrorMessage = MESSAGE_SERVER_LOST;
    Combat_SendMovePathPacket(&hero, &hero.Object);
    assert(!hero.Movement && sent == 14 * 8 + 1);
    puts("PASS C1:10 directions and endpoints for 1-14 steps, mid-chase refresh, wall, busy, empty, oversized and lost server");
}
