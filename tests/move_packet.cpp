// Check C1:10 before transmission, with the same route interpretation as CGMoveRecv.
#include "stdafx.h"
#include "game/terrain/TowerGrid.h"
#include <cassert>

namespace TowerGrid { Surface floor{}; }
DWORD ErrorMessage = 0, MouseUpdateTimeMax = 0;
CNetwork gNetwork;
static CHARACTER hero{};
static int sent;

void CNetwork::SendC1(const BYTE* msg, int len)
{
    ++sent;
    assert(msg[0] == 0xC1 && msg[1] == len && msg[2] == 0x10 && len <= 13);
    const BYTE* path = msg + 5;
    assert((path[0] >> 4) == 3); // east from previous target (199,75) to path origin
    const int steps = path[0] & 15;
    assert(steps + 1 == hero.PathNum && len == 6 + (steps + 1) / 2);
    int x = msg[3], y = msg[4];
    assert(x == hero.PathX[0] && y == hero.PathY[0]);
    constexpr int dx[] = {-1,0,1,1,1,0,-1,-1}, dy[] = {-1,-1,-1,0,1,1,1,0};
    for (int n = 1; n <= steps; ++n) {
        const BYTE pair = path[(n + 1) / 2];
        const int direction = n % 2 ? pair >> 4 : pair & 15;
        assert(direction < 8);
        x += dx[direction];
        y += dy[direction];
        assert(x == hero.PathX[n] && y == hero.PathY[n]);
        assert(TowerGrid::WallAt(x, y) == 0);
    }
}

int main()
{
    for (int steps = 1; steps <= 14; ++steps) {
        for (int dx = -1; dx <= 1; ++dx)
            for (int dy = -1; dy <= 1; ++dy) {
                if (!dx && !dy) continue;
                hero = {};
                hero.TargetX = 199; hero.TargetY = 75;
                const int x = 200 + dx * steps, y = 75 + dy * steps;
                assert(Path_FindRoute(200, 75, x, y, FieldAddress(reinterpret_cast<BYTE*>(&hero), &hero.PathCurrent), 0.f));
                assert(hero.PathNum == steps + 1);
                assert(hero.PathX[steps] == x && hero.PathY[steps] == y);
                Combat_SendMovePathPacket(&hero, &hero.Object);
                assert(hero.Movement == 1);
            }
    }
    assert(sent == 14 * 8);
    // A bend around a wall must retain the order of the two directions in a byte.
    TowerGrid::floor.wall[TowerGrid::Index(204, 75)] = LiteMaps::Blocked;
    assert(Path_FindRoute(200, 75, 214, 75, FieldAddress(reinterpret_cast<BYTE*>(&hero), &hero.PathCurrent), 0.f));
    assert(hero.PathNum == 15 && hero.PathX[14] == 214 && hero.PathY[14] == 75);
    Combat_SendMovePathPacket(&hero, &hero.Object);
    assert(sent == 14 * 8 + 1);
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
    puts("PASS C1:10 directions and endpoints for 1-14 steps, wall, busy, empty, oversized and lost server");
}
