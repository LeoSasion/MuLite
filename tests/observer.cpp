// Actual viewport receiver, steering, movement speed and path encoder.
// Supply a prepared tower floor. A second argument saves outgoing moves for
// the GameServer replay. The first run deliberately also tests unmarked moves.
#include "stdafx.h"
#include "assets/data/ContentCatalog.h"
#include "game/terrain/TowerFloor.h"
#include "game/terrain/TowerGrid.h"
#include "net/Recv/NetRecv.h"
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>
#include <cstring>

static CHARACTER actors[400];
char* Hero = reinterpret_cast<char*>(actors);
std::uintptr_t CharactersClient = reinterpret_cast<std::uintptr_t>(actors);
std::uintptr_t DAT_07d78068, DAT_055c9e44;
float FloatZero;
float Math_DegreesToRadians = 0.017453292f;
unsigned short g_HeroKey = 9000;
bool AcceptHeroPosition(int map, int x, int y, bool) { return LiteMaps::Playable(map,x,y); }
float RequestTerrainHeight(float, float) { return 0; }
void* SetAction(OBJECT* o, int action) { o->CurrentAction = action; return o; }
DWORD ErrorMessage, MouseUpdateTimeMax;
alignas(ITEM) static BYTE machine[0x584]{};
void* CharacterMachine = machine;
CContentCatalog gContentCatalog;
int CContentCatalog::GetItemBehavior(int type) const { return type; }
CNetwork gNetwork;

using Packet = std::array<BYTE, 13>;
static std::vector<Packet> moves;
void CNetwork::SendC1(const BYTE* msg, int size)
{
    assert(size >= 6 && size <= 13 && msg[1] == size && msg[2] == 0x10);
    moves.emplace_back();
    std::memcpy(moves.back().data(), msg, size);
}

static CHARACTER& actor = actors[399];
static void receive(int x, int y, int dir, int steps, int key = 9001, int size = 8)
{
    BYTE msg[]{0xc1,8,0x10,BYTE(key >> 8),BYTE(key),BYTE(x),BYTE(y),BYTE(dir << 4 | steps)};
    NetRecv_10(msg, size, 0x10, 0, false);
}

static CHARACTER archer(int x, int y, int hand)
{
    CHARACTER c{};
    c.Key = 9001;
    c.Object.Live = c.Object.Kind = 1;
    c.Object.Type = 390;
    c.Object.Position[0] = x * 100 + 50;
    c.Object.Position[1] = y * 100 + 50;
    c.PositionX = x;
    c.PositionY = y;
    c.Class = 10;
    c.Run = 40;
    c.Wing.Type = c.Helper.Type = c.Weapon[1-hand].Type = -1;
    c.Weapon[hand].Type = hand ? 533 : 541;
    return c;
}

static void controls()
{
    actor = archer(190,60,1);
    receive(202,60,2,0);
    assert(actor.Movement && actor.PathNum == 13);
    actor.PathCurrent = 6;
    actor.PathSubstep = 2;
    actor.PositionX = 197;
    actor.Object.Position[0] = 19700;
    TowerGrid::Occupy(197,60);
    const auto saved = actor;
    auto same = [&](int direction) {
        auto expected = saved;
        expected.TargetAngle = direction;
        assert(!std::memcmp(&expected, &actor, sizeof(actor)));
    };
    receive(202,60,3,12,9001,7);
    same(2);
    receive(202,60,3,12,9002);
    same(2);
    receive(202,60,3,12);
    same(3);
    for (int i = 0; i < 17; ++i) {
        actor = saved;
        int x=202, y=60, hint=12;
        switch (i) {
        case 0: hint=0; break; // old server, stop, or genuine same-endpoint reroute
        case 1: hint=11; break;
        case 2: actor.PathNum=255; break;
        case 3: actor.PathCurrent=11; break;
        case 4: actor.PathSubstep=4; break;
        case 5: actor.PathX[12]=201; break;
        case 6: actor.PositionX=194; break;
        case 7: actor.TargetX=203; break;
        case 8: actor.PathY[9]=90; break;
        case 9: actor.Movement=0; break;
        case 10: actor.Weapon[1].Type=-1; break;
        case 11: actor.Class=1; break;
        case 12: actor.Run=20; break;
        case 13: TowerGrid::Occupy(199,60); break;
        case 14: y=61; break;
        case 15: actor.PathNum=0; break;
        case 16: actor.JumpTime=1; break;
        }
        receive(x,y,4,hint);
        assert(actor.Movement && !actor.PathCurrent && !actor.PathSubstep);
        assert(actor.TargetAngle==4 && actor.TargetX==x && actor.TargetY==y);
        if (i==13) {
            for (int j=1; j<actor.PathNum; ++j)
                assert(actor.PathX[j]!=199 || actor.PathY[j]!=60);
            TowerGrid::ClearOccupants();
        }
    }
    actor=archer(190,60,0);
    receive(202,72,2,0);
    actor.PathCurrent=6;
    actor.PathSubstep=2;
    actor.PositionX=197;
    actor.PositionY=67;
    TowerGrid::Occupy(198,67);
    TowerGrid::Occupy(197,68);
    receive(202,72,4,12);
    assert(actor.Movement && !actor.PathCurrent && !actor.PathSubstep);
    TowerGrid::ClearOccupants();
    actor=saved;
    actor.Dead=1;
    receive(202,60,7,12);
    assert(actor.TargetAngle==2 && actor.PathCurrent==6);
    actor=saved;
    actor.Appear=1;
    receive(189,63,1,12);
    assert(actor.TargetX==189 && actor.TargetAngle==1 && actor.PathCurrent==6);
    actor=saved;
    BYTE correction[]{0xc1,7,0x11,0x23,0x29,194,60};
    NetRecv_11(correction,7,0x11,0,false);
    assert(actor.JumpTime && actor.PositionX==194 && actor.TargetX==194);
    receive(202,60,5,12);
    assert(!actor.PathCurrent && actor.PathX[0]==194);
    // A later ordinary redirect supersedes even a marked refresh.
    actor=saved;
    receive(201,59,6,0);
    receive(202,60,5,12);
    assert(!actor.PathCurrent && actor.PathX[0]==197 && actor.TargetX==202);
    actors[0]=saved;
    actors[0].Key=g_HeroKey;
    receive(205,60,5,12,g_HeroKey);
    assert(actors[0].TargetAngle==5 && actors[0].PositionX==197 && actors[0].PathCurrent==6);
    receive(0,0,2,12,g_HeroKey);
    assert(actors[0].TargetAngle==5);
}

using Trace = std::vector<std::array<float,2>>;
static Trace fly(const CHARACTER& initial, int tx, int ty, int refresh, int dir, int hint)
{
    actor = initial;
    receive(tx,ty,refresh<0?dir:1,0);
    Trace trace;
    while (actor.Movement) {
        assert(trace.size()<300);
        if (int(trace.size())==refresh) {
            receive(tx,ty,dir,hint);
            assert(actor.TargetAngle==dir);
        }
        MoveMonsterClient(&actor,&actor.Object);
        trace.push_back({actor.Object.Position[0],actor.Object.Position[1]});
    }
    assert(actor.PositionX==tx && actor.PositionY==ty);
    assert(actor.Object.Angle[2] == (dir-1)*45.f);
    return trace;
}

int main(int argc, char** argv)
{
    assert(argc==2 || argc==3);
    Tower::ready=true;
    controls();
    TowerFloor::Data map;
    auto* floorFile=std::fopen(argv[1],"rb");
    assert(TowerFloor::Read(floorFile,map));
    std::fclose(floorFile);
    TowerGrid::Load(map);
    FILE* exportFile=argc==3 ? std::fopen(argv[2],"wb") : nullptr;
    assert(argc==2 || exportFile);
    std::mt19937 rnd(8910);
    int trials=0, changed=0, changedZero=0, late=0;
    float maximum=0;
    for (int n=0; n<784; ) {
        assert(++trials<200000);
        int sx=162+rnd()%86, sy=1+rnd()%138;
        int tx=sx+int(rnd()%29)-14, ty=sy+int(rnd()%29)-14;
        if (TowerGrid::WallAt(sx,sy) || TowerGrid::WallAt(tx,ty)) continue;
        int hand=n%2;
        auto& hero=actors[0];
        hero=archer(sx,sy,hand);
        hero.Key = g_HeroKey;
        if (!Path_FindRoute(sx,sy,tx,ty,&hero.PathCurrent,0)) continue;
        const int steps=hero.PathNum-1;
        if (steps<9 || hero.PathX[steps]!=tx || hero.PathY[steps]!=ty) continue;
        auto* gear=AsItem(machine+536);
        gear[hand].Type=hand?133:141;
        gear[hand].Durability=30;
        gear[1-hand].Type=-1;
        hero.MovementType=3;
        moves.clear();
        Combat_SendMovePathPacket(&hero,&hero.Object);
        int tick=0, midpoint=0;
        while (++tick<300) {
            int prev=hero.PathCurrent;
            if (Combat_AdvanceHeroPath(&hero)) break;
            if (prev!=hero.PathCurrent && hero.PathCurrent==steps/2) midpoint=tick;
            MoveCharacterPosition(&hero);
        }
        assert(tick<300 && moves.size()==2 && midpoint && hero.PositionX==tx && hero.PositionY==ty);
        if (exportFile) {
            std::fprintf(exportFile,"%d %d %d %d %d",hand,tx,ty,midpoint,tick);
            for (auto& packet:moves) for (BYTE b:packet) std::fprintf(exportFile," %d",b);
            std::fputc('\n',exportFile);
        }
        if (n++>=265) continue;
        const auto start=archer(sx,sy,hand);
        const int dir=moves[1][5]>>4;
        // Match terminal facing in the control. MoveMonsterClient also steps
        // once after setting the final angle on the arrival tick.
        auto base=fly(start,tx,ty,-1,dir,0);
        for (int delay:{-5,-3,-2,-1,0,1,2,3,5}) {
            auto old=fly(start,tx,ty,midpoint+delay,dir,0);
            auto now=fly(start,tx,ty,midpoint+delay,dir,steps);
            if (now!=base) std::fprintf(stderr, "mismatch n=%d src=%d,%d dst=%d,%d off=%d lengths %zu,%zu\n",n,sx,sy,tx,ty,delay,now.size(),base.size());
            assert(now==base);
            float deviation=0;
            for (size_t j=0;j<std::min(old.size(),base.size());++j)
                deviation=std::max(deviation,std::hypot(old[j][0]-base[j][0],old[j][1]-base[j][1]));
            maximum=std::max(maximum,deviation);
            if (deviation>1.f) { // one model unit = 0.01 grid cell
                ++changed;
                if (!delay) ++changedZero;
            }
            late+=old.size()!=base.size();
        }
    }
    if (exportFile) assert(std::fclose(exportFile)==0);
    assert(changedZero && maximum>1);
    std::printf("PASS observer: 265 routes x 9 offsets. Unmarked >0.01 tile %d (zero offset %d), max %.3f tiles, arrival tick changed %d. Marked changes 0. 784 pursuits.\n",
                changed,changedZero,maximum/100.f,late);
}
