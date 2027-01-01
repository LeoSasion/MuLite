// Exercise real spawn, equipment, teardown, pathfinding and remote movement.
// The archer accelerates from rest after every reentry.
#include "stdafx.h"
#include "game/entity/EntityName.h"
#include "net/NetText.h"
#include "ui/hud/HealthBar.h"
#include "scenes/ObjectRegistry.h"
#include "assets/data/ContentCatalog.h"
#include "game/terrain/TowerFloor.h"
#include "game/terrain/TowerGrid.h"
#include "net/Recv/NetRecv.h"
#include "net/PacketInbox.h"
#include <cstdlib>
#include <array>
#include <cassert>
#include <cstdio>
#include <vector>
#include <cstring>

// No device, renderer, custom items or external text library are needed.
// The viewport fixtures have fixed ASCII names and vanilla gear.
void UnexpectedPacket(BYTE*,int,BYTE,BYTE,bool) { std::abort(); }
namespace ArenaPanel { void Receive(BYTE*,int,BYTE,BYTE,bool) { std::abort(); } }
namespace PaladinCast { void Receive(BYTE*,int,BYTE,BYTE,bool) { std::abort(); } }
HRESULT PlayBuffer(int,const OBJECT*,BOOL) { return 0; }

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
DWORD HeroIndex;
static BMD models[391]{};
std::uintptr_t Models = reinterpret_cast<std::uintptr_t>(models);
void RenderSnapshots_NewCharacter(const void*) {}
void DeleteCloth(CHARACTER*, OBJECT*, PART_t*) {}
void operator_delete(void* p) { ::operator delete(p); }
void ReleaseCharacterVisuals(CHARACTER*);
void CContentCatalog::ClearEntityParts(const void*) {}
namespace PaladinCast { void Reset(CHARACTER*) {} }
void Party_RefreshViewportLinks() {}
CHealthBar gHealthBar;
void CHealthBar::Remove(WORD) {}
float* CreateEffect(int, float*, float*, float*, float*, float*, float*, float*, byte) { return nullptr; }
void CContentCatalog::SetEntityPart(const void*,int,int) { std::abort(); }
const Proto::CATALOG_PET* CContentCatalog::GetPet(int) const { std::abort(); }
int CContentCatalog::GetWingItem(int) const { std::abort(); }
int CContentCatalog::GetItemModel(int) const { std::abort(); }
namespace TextEngine {
bool IsValid(std::string_view) { return true; }
std::string Sanitize(std::string_view) { std::abort(); }
std::size_t CopyTruncated(char* out,std::size_t cap,std::string_view text) {
    assert(text.size()<cap);
    if (!text.empty()) std::memcpy(out,text.data(),text.size());
    out[text.size()]='\0';
    return text.size();
}
}
void DeleteBug(intptr_t) {}
void CreateBug(int,void*,void*,int) { std::abort(); }
void SetCharacterScale(CHARACTER*) {}
extern "C" void CreateTeleportEnd(OBJECT*) { std::abort(); }
void ApplyPersistentSkillEffect97k(BYTE*,WORD flags,BYTE) { assert(!flags); }
OBJECT Butterfles[10]{};
DWORD MoveSceneFrame;
int Terrain_GetTileIndex(unsigned x, unsigned y) { return x | (y << 8); }

using Frame = PacketInbox::Bytes;
using Trace = std::vector<std::array<float, 2>>;
static CHARACTER& actor = actors[1];
static constexpr int key = 9001, x = 204, y = 6;

static void dispatch(Frame packet)
{
    assert(GameInbox().Split(packet) && packet.empty());
    Net_ProcessPacket();
}

static void leave()
{
    dispatch({0xc1, 6, 0x14, 1, BYTE(actor.Key >> 8), BYTE(actor.Key)});
    assert(!actor.Object.Live);
}

static void move(int tx, int ty, int dir, int steps, int id = key)
{
    dispatch({0xc1, 8, 0x10, BYTE(id >> 8), BYTE(id), BYTE(tx), BYTE(ty), BYTE(dir << 4 | steps)});
}

static void spawn(int hand, int steps, int dir, int id = key)
{
    // One real C2 viewport entry. The target can differ from the current
    // position when the server adds an already moving player to our viewport.
    constexpr int name = NetText::CharacterNameSize, stride = 46 + name;
    Frame p{0xc2, 0, BYTE(5 + stride), 0x12, 1};
    p.resize(5 + stride);
    BYTE* e = p.data() + 5;
    e[0] = id >> 8;
    e[1] = BYTE(id);
    e[2] = x;
    e[3] = y;
    e[4] = 0x50;
    e[5] = hand ? 255 : 141;
    e[6] = hand ? 133 : 255;
    e[7] = e[8] = 255;
    e[9] = 0xaf; // boots, no wings or pet
    e[10] = 8;   // +5 boots so SetPlayerWalk can build up to a run
    e[13] = 0xf0;
    std::memcpy(e + 18, "Ranger", 6);
    e[18 + name] = x + steps;
    e[19 + name] = y;
    e[20 + name] = BYTE(dir << 4 | 3);
    std::memset(e + 26 + name, 0xff, 18);
    dispatch(p);
    assert(actor.Object.Live && actor.Key == id && !actor.Dead && !actor.JumpTime);
    assert(!actor.Run && !actor.Movement && !actor.PathNum && !actor.PathCurrent);
    assert(actor.Class == 10 && actor.Weapon[hand].Type == (hand ? 533 : 541));
    assert(actor.BodyPart[5].Level == 5 && !actor.SafeZone);
    assert(actor.Object.Angle[2] == (dir - 1) * 45.f);
    assert(actor.PositionX == x && actor.PositionY == y && actor.TargetX == x + steps && actor.TargetY == y);
}

static void tick()
{
    MoveMonsterClient(&actor, &actor.Object);
}

static Trace finish(int steps, int dir)
{
    Trace trace;
    while (actor.Movement) {
        assert(trace.size() < 300);
        tick();
        trace.push_back({actor.Object.Position[0], actor.Object.Position[1]});
    }
    assert(actor.PositionX == x + steps && actor.PositionY == y && !actor.Run);
    assert(actor.Object.Angle[2] == (dir - 1) * 45.f);
    return trace;
}

static void reenter(int hand, int dir, int mode)
{
    // Refresh a live slot, reenter with the same key, or reuse a released
    // slot for a different player. In every case the previous 0x10 faces away.
    const int previous = key + (mode == 2);
    spawn(1 - hand, 0, 1, previous);
    move(x + 14, y, (dir + 4) & 7, 0, previous);
    for (int t = 0; t < 45; ++t) tick();
    assert(actor.Movement && actor.Run == 40 && actor.PathCurrent && actor.PathSubstep);
    if (mode != 0) leave();
    spawn(hand, 14, dir);
    if (previous != key) {
        move(x, y, 7, 0, previous);
        dispatch({0xc1, 7, 0x11, BYTE(previous >> 8), BYTE(previous), x, y + 1});
        assert(actor.TargetX == x + 14 && actor.TargetY == y && !actor.JumpTime);
    }
    tick();
    assert(actor.Movement && !actor.PathCurrent && !actor.PathSubstep);
    finish(14, dir);
    leave();
}

static Trace detour(int hand, int steps, int refresh, int hint)
{
    spawn(hand, steps, 3);
    // When the observer joins, one occupied cell forces a different path of
    // the same length. It clears before the pursuit refresh can arrive.
    const int obstacle = x + steps - 2;
    TowerGrid::Occupy(obstacle, y);
    tick();
    TowerGrid::ClearOccupants();
    assert(actor.Movement && actor.PathNum == steps + 1);
    assert(actor.PathX[steps - 2] == obstacle && actor.PathY[steps - 2] != y);
    for (int t = 1; t <= refresh; ++t) {
        tick();
        assert(actor.Run == t);
    }
    const int current = actor.PathCurrent, substep = actor.PathSubstep;
    assert(current > 0 && current + 1 < steps);
    if (hint >= 0) {
        move(x + steps, y, 3, hint);
        if (hint && refresh == 40) {
            assert(actor.PathCurrent == current && actor.PathSubstep == substep);
            assert(actor.PathY[steps - 2] != y);
        } else {
            // Legacy 0x10 and even a marked packet before acceleration both
            // replan from the current grid position, now on a free straight line.
            assert(!actor.PathCurrent && !actor.PathSubstep);
            assert(actor.PathNum < steps + 1 && actor.PathNum >= 3);
            assert(actor.PathY[actor.PathNum - 3] == y);
        }
    }
    auto trace = finish(steps, 3);
    leave();
    return trace;
}

int main(int argc, char** argv)
{
    assert(argc == 2);
    Tower::ready = true;
    TowerFloor::Data map;
    auto* file = std::fopen(argv[1], "rb");
    assert(file && TowerFloor::Read(file, map));
    std::fclose(file);
    TowerGrid::Load(map);
    models[390].NumBones = 1;
    actors[0].Object.Live = 1;
    actors[0].Key = g_HeroKey;
    for (int hand : {0, 1}) {
        for (int dir = 0; dir < 8; ++dir)
            for (int mode : {0, 1, 2}) reenter(hand, dir, mode);
        for (int steps = 9; steps <= 14; ++steps) {
            const auto legacy = detour(hand, steps, 39, 0);
            assert(detour(hand, steps, 39, steps) == legacy);
            const auto uninterrupted = detour(hand, steps, 40, -1);
            assert(detour(hand, steps, 40, steps) == uninterrupted);
            assert(detour(hand, steps, 40, 0) != uninterrupted);
        }
    }
    ReleaseCharacterVisuals(&actor);
    assert(SceneObjects::Bones().empty());
    std::puts("PASS 48 viewport refresh/reentry cases, 60 temporary-detour runs, both weapons, Run 39/40");
}
