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
#include <cmath>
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
void ReleaseCharacterVisuals(CHARACTER*);
void CContentCatalog::ClearEntityParts(const void*) {}
namespace PaladinCast { void Reset(CHARACTER*) {} }
void Party_RefreshViewportLinks() {}
CHealthBar gHealthBar;
void CHealthBar::Remove(WORD) {}
float* CreateEffect(int, float*, float*, float*, float*, float*, float*, float*, byte) { return nullptr; }
static std::array<int, 9> parts;
static bool checkingGear;
static int helper;
void CContentCatalog::SetEntityPart(const void* target, int part, int item) {
    assert(checkingGear && target == actors && parts.at(part) == -1);
    parts.at(part) = item;
}
const Proto::CATALOG_PET* CContentCatalog::GetPet(int id) const {
    assert(checkingGear && helper == -1);
    helper = id;
    return nullptr;
}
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

// MoveCharacter's unrelated animation, combat, platform and effects hooks.
#include "platform/ITimer.h"
#include "platform/IInput.h"
#include "app/config/UserSettings.h"
void Alpha(OBJECT*) {}
extern "C" bool CharacterAnimation(intptr_t, intptr_t) { return true; }
namespace PaladinCast { void Tick(CHARACTER*) {} }
namespace Platform {
ITimer& GetTimer() { std::abort(); }
IInput& GetInput() { std::abort(); }
}
CUserSettings gUserSettings;
int SelectedCharacter=-1;
DWORD CurrentSkill;
void* CharacterAttribute;
int g_iLimitAttackTime;
alignas(16) char g_BoneScratch[200 * 0x30];
alignas(16) char g_RenderPool_07c608a8[100 * 0x2f0];
uintptr_t g_TrailOwner[100];
JOINT Joints[kJointPoolSize];
void AttackEffect(intptr_t) { std::abort(); }
bool AttackStage(intptr_t,intptr_t) { std::abort(); }
void BMD_Animation(void*,float*,float,unsigned,unsigned char,unsigned*,float*,char,char) { std::abort(); }
int CalculateAttackSpeed(BYTE*) { std::abort(); }
void CreateArrows(intptr_t,intptr_t,intptr_t,WORD,WORD,WORD) { std::abort(); }
void CreateBlood(intptr_t) { std::abort(); }
extern "C" void DeleteJoint(int,intptr_t,int) { std::abort(); }
void Effect_SkillImpactBurst(int,intptr_t,float*,float*) { std::abort(); }
void Effect_SpawnBombRing(float*) { std::abort(); }
int FindHotKey(int) { std::abort(); }
void* Joint_Create(int,float*,float*,float*,unsigned,intptr_t,float,short,unsigned char) { std::abort(); }
float10 Math_Fabs(float a) { return std::fabs(a); }
int Particle_Spawn(int,float*,float*,float*,int,float,intptr_t) { std::abort(); }
void RenderFxSnapshots_New(const void*) { std::abort(); }
int Stats_CalcBase(BYTE*) { std::abort(); }
const ITEM* Stats_CalcMagicDmgRange(BYTE*) { std::abort(); }
void AngleMatrix(float*,float(*)[4]) { std::abort(); }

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
    MoveCharacter(reinterpret_cast<intptr_t>(&actor));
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

// Deliver a real 0x11 and exercise the client in MoveCharacterClient order.
// Merely checking the grid immediately after delivery misses stale movement
// on the next frame, and a stale slide after the next destination arrives.
static void correction(int cx, int cy, int id = key)
{
    dispatch({0xc1, 7, 0x11, BYTE(id >> 8), BYTE(id), BYTE(cx), BYTE(cy)});
}

static void running(int hand)
{
    spawn(hand, 14, 3);
    for (int i = 0; i < 45; ++i) tick();
    assert(actor.Movement && actor.Run == 40 && actor.PathCurrent && actor.PathSubstep);
}

static void slide(int cx, int cy, int count)
{
    auto& pos = actor.Object.Position;
    for (int t = 0; t < count; ++t) {
        const float px = pos[0], py = pos[1];
        const bool active = actor.JumpTime;
        tick();
        const float factor = active ? 0.2f : 0.f;
        assert(!actor.Movement && actor.PositionX == cx && actor.PositionY == cy);
        assert(std::abs(pos[0] - (px + (100 * cx + 50 - px) * factor)) < 0.01f);
        assert(std::abs(pos[1] - (py + (100 * cy + 50 - py) * factor)) < 0.01f);
    }
}

static Trace redirect(int hand, int delay, int hint, bool blocked)
{
    running(hand);
    const int cx = x + 4, cy = y + !blocked;
    correction(cx, cy);
    assert(actor.JumpTime == 1 && !actor.Movement && !actor.Run);
    assert(!actor.PathNum && !actor.PathCurrent && !actor.PathSubstep);
    if (blocked) {
        // A local occupancy mismatch can delay the new route. The slide
        // must keep converging on 0x11, never through a blocker to 0x10.
        for (int i = -1; i <= 1; ++i)
            for (int j = -1; j <= 1; ++j)
                if (i || j) TowerGrid::Occupy(cx + i, cy + j);
    } else {
        slide(cx, cy, delay);
    }
    move(x + 14, y, 3, hint);
    assert(actor.TargetX == x + 14 && actor.TargetY == y);
    if (blocked) {
        assert(!actor.Movement);
        slide(cx, cy, delay);
        TowerGrid::ClearOccupants();
        tick();
    }
    assert(actor.Movement && !actor.PathCurrent && !actor.PathSubstep);
    assert(actor.PathX[0] == cx && actor.PathY[0] == cy);
    const float px = actor.Object.Position[0], py = actor.Object.Position[1];
    auto trace = finish(14, 3);
    assert(!trace.empty() && std::hypot(trace[0][0] - px, trace[0][1] - py) <= 15.1f);
    leave();
    return trace;
}

static void correctionControls()
{
    running(1);
    const auto active = actor;
    for (int mode : {0, 1, 2, 3}) {
        if (mode == 0) actor.Dead = 1;
        if (mode == 1) actor.Appear = 1;
        if (mode == 2) actor.Object.Type = 322;
        if (mode == 3) actor.Object.Kind = 2;
        correction(x + 4, y);
        assert(actor.Movement && actor.PathCurrent == active.PathCurrent);
        assert(actor.JumpTime == 1 && actor.PositionX == x + 4);
        actor = active;
    }
    // A pending cast need not have a walking animation. A correction must
    // discard its path without forcing idle or clearing the queued action.
    actor.Object.CurrentAction = 62;
    actor.SkillStage = 1;
    actor.StormTime = 5;
    correction(x + 4, y);
    assert(!actor.Movement && !actor.Run && actor.SkillStage == 1 && actor.Object.CurrentAction == 62);
    actor.SkillStage = 0;
    slide(x + 4, y, 2);
    assert(actor.StormTime == 3 && actor.JumpTime == 3);
    correction(x + 5, y + 1);
    assert(actor.StormTime == 3 && actor.JumpTime == 1);
    slide(x + 5, y + 1, 2);
    correction(x + 6, y + 1);
    move(x + 6, y + 1, 7, 0);
    assert(!actor.Movement && actor.TargetAngle == 7 && actor.JumpTime == 1);
    slide(x + 6, y + 1, 16);
    assert(!actor.JumpTime && !actor.StormTime);
    slide(x + 6, y + 1, 100);
    leave();

    auto& hero = actors[0];
    hero.Object.Type = 390;
    hero.Movement = hero.PathNum = hero.PathCurrent = hero.PathSubstep = 1;
    correction(0, 0, g_HeroKey);
    assert(hero.Movement && !hero.JumpTime);
    correction(x, y, g_HeroKey);
    assert(!hero.Movement && !hero.PathNum && !hero.PathCurrent && !hero.PathSubstep);
    assert(hero.JumpTime == 1 && hero.PositionX == x && hero.PositionY == y);
}

void ApplyCustomEquipment(BYTE*, const BYTE*);

static void checkGearAlignment()
{
    checkingGear = true;
    constexpr WORD ids[9] = {512, 0xffff, 511, 513, 0, 1307, 0xfffe, 714, 902};
    for (int offset : {0, 1}) {
        alignas(WORD) BYTE packet[19]{};
        auto* data = packet + offset;
        for (int i = 0; i < 9; ++i) {
            data[2*i] = BYTE(ids[i]);
            data[2*i+1] = BYTE(ids[i] >> 8);
        }
        parts.fill(-1);
        helper = -1;
        ApplyCustomEquipment(reinterpret_cast<BYTE*>(actors), data);
        const std::array<int, 9> expected{-1, 513, -1, 1307, 0xfffe, 512, -1, 714, 902};
        assert(parts == expected && helper == 902);
    }
    checkingGear = false;
    std::puts("PASS aligned and odd-offset equipment, all nine slot mappings and helper lookup");
}

int main(int argc, char** argv)
{
    checkGearAlignment();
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
    correctionControls();
    for (int hand : {0, 1})
        for (int delay : {0, 1, 3, 15, 16, 40})
            for (bool blocked : {false, true}) {
                const auto legacy = redirect(hand, delay, 0, blocked);
                assert(redirect(hand, delay, 14, blocked) == legacy);
            }
    std::puts("PASS 48 correction/redirect runs, repeated corrections, attack and actor controls");
    ReleaseCharacterVisuals(&actor);
    assert(SceneObjects::Bones().empty());
    std::puts("PASS 48 viewport refresh/reentry cases, 60 temporary-detour runs, both weapons, Run 39/40");
}
