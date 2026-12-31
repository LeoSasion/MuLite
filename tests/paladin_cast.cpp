// In-process GameServer regression tests. See test_paladin_cast.sh for linking.
#include "stdafx.h"
#include "PaladinSkills.h"
#include "Attack.h"
#include "HackPacketCheck.h"
#include "ItemManager.h"
#include "Map.h"
#include "Party.h"
#include "Protocol.h"
#include "ServerInfo.h"
#include "SkillManager.h"
#include "Viewport.h"
#include "combat_soak.h"
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

using namespace Paladin;

struct Frame {
    int index;
    std::vector<BYTE> bytes;
};
static std::vector<Frame> frames;
static int impact = -1;

// Only the final socket send is replaced. Retain skill and position packets in order.
extern "C" bool __wrap__ZN14CSocketManager8DataSendEiPhi(void*, int index, BYTE* msg, int size)
{
    if (size >= 17 && msg[2] == 0x15) impact = msg[7];
    if (size >= 3 && (msg[2] == 0xe9 || msg[2] == 0x11))
        frames.push_back({index, {msg, msg + size}});
    return true;
}

static void place(LPOBJ p, int x, int y)
{
    gTower.DelStandAttr(p->OldX, p->OldY);
    p->X = p->TX = p->OldX = x;
    p->Y = p->TY = p->OldY = y;
    gTower.SetStandAttr(x, y);
}

static LPOBJ makePlayer(int index)
{
    assert(gObjAllocData(index));
    auto* p = &gObj[index];
    p->Index = index;
    p->Type = OBJECT_USER;
    gObjCharZeroSet(index);
    p->Connected = OBJECT_ONLINE;
    p->State = OBJECT_PLAYING;
    p->Live = 1;
    p->Life = p->MaxLife = 10000;
    p->Level = 400;
    p->Class = CLASS_DK;
    p->DBClass = DB_CLASS_PALADIN;
    p->ChangeUp = 1;
    p->Strength = p->Dexterity = p->Vitality = p->Energy = 1500;
    // Make the base hit deterministic so the damage assertions can be exact.
    p->AttackSuccessRate = 1000;
    p->DefenseSuccessRate = 0;
    p->PhysiDamageMinLeft = p->PhysiDamageMaxLeft = 100;
    p->PhysiDamageMinRight = p->PhysiDamageMaxRight = 100;
    p->DamageMultiplierRate = 200;
    return p;
}

static void equip(LPOBJ p, int slot, int id)
{
    auto& item = p->Inventory[slot];
    item.Clear();
    item.m_Serial = id + 100;
    item.m_Durability = 30;
    item.Convert(id, 0, 0, 0, 0);
    item.m_IsValidItem = true;
    assert(item.IsItem());
}

// Locate an open stretch in the loaded map instead of assuming fixed combat tiles.
static bool clearLane(int x, int y)
{
    for (int i = x; i <= x + 8; ++i)
        for (int j = y; j <= y + 1; ++j)
            if (gTower.GetAttr(i, j) || LiteMaps::Inside(gTower.Rules().safe, i, j))
                return false;
    return true;
}

static void verifyGuard(LPOBJ a, LPOBJ b, int x, int y)
{
    assert(Cast(a, 0, NoTarget, 0) == Invalid);
    assert(Cast(a, Guard, NoTarget, 0) == NeedShield);
    equip(a, 1, GET_ITEM(6, 0)); // Plain shields without a skill option qualify.
    equip(b, 1, GET_ITEM(6, 0));
    a->DBClass = DB_CLASS_BK;
    assert(Cast(a, Guard, NoTarget, 0) == Invalid);
    a->DBClass = DB_CLASS_PALADIN;
    a->Inventory[1].m_Durability = 0;
    assert(Cast(a, Guard, NoTarget, 0) == NeedShield);
    a->Inventory[1].m_Durability = 10;
    equip(a, 8, GET_ITEM(13, 3));
    assert(Cast(a, Guard, NoTarget, 0) == Invalid);
    a->Inventory[8].Clear();
    a->Life = 0;
    assert(Cast(a, Guard, NoTarget, 0) == Invalid);
    a->Life = 10000;
    place(a, LiteMaps::HomeX, LiteMaps::HomeY);
    assert(Cast(a, Guard, NoTarget, 0) == Safe);
    place(a, x, y);

    assert(Cast(a, Guard, NoTarget, 0) == Success);
    assert(ReduceDamage(a, 100, 299) == 0);
    assert(ReduceDamage(a, 100, 300) == 40);
    assert(ReduceDamage(a, 100, 1199) == 40);
    assert(ReduceDamage(a, 100, 1200) == 100);
    assert(Cast(a, Bash, b->Index, 299) == Cooldown);
    assert(Cast(a, Guard, NoTarget, 2999) == Cooldown);
    assert(Cast(a, Guard, NoTarget, 3000) == Success);
    ++a->Inventory[1].m_Serial;
    assert(ReduceDamage(a, 100, 3010) == 100);
}

static void verifyMovement(LPOBJ a, LPOBJ b, int x, int y)
{
    assert(Cast(a, Bash, a->Index, 3300) == InvalidTarget);
    assert(Cast(a, Bash, OBJECT_START_NPC, 3300) == InvalidTarget);
    assert(Cast(a, Bash, NoTarget, 3300) == InvalidTarget);
    a->PartyNumber = 0;
    gParty.m_PartyInfo[0].Count = 2;
    gParty.m_PartyInfo[0].Index[1] = b->Index;
    assert(Cast(a, Bash, b->Index, 3300) == InvalidTarget);
    a->PartyNumber = -1;
    place(b, LiteMaps::HomeX, LiteMaps::HomeY);
    assert(Cast(a, Bash, b->Index, 3300) == Safe);
    place(b, x + 2, y);
    b->PathCount = 3;
    b->PathCur = 2;
    assert(Cast(a, Bash, b->Index, 3300) == Success);
    assert(b->Life == 9900 && b->X == x + 4 && b->PathCount == 0 && b->PathCur == 0);
    assert(Cast(a, Bash, b->Index, 3600) == Cooldown);
    assert(Cast(a, Charge, b->Index, 3599) == Cooldown);

    // An occupied tile, wall, gap or safe zone must prevent crossing.
    gTower.SetStandAttr(x + 2, y);
    assert(Cast(a, Charge, b->Index, 3600) == Blocked);
    gTower.DelStandAttr(x + 2, y);
    auto& terrain = const_cast<LiteMaps::TowerConfig&>(gTower.Rules()).terrain;
    auto& cell = terrain[LiteMaps::Offset(x + 2, y)];
    for (int attr : {MAP_ATTR_SAFTYZONE, MAP_ATTR_BLOCK, MAP_ATTR_HOLLOW}) {
        cell = attr;
        assert(Cast(a, Charge, b->Index, 3600) == (attr == MAP_ATTR_SAFTYZONE ? Safe : Blocked));
    }
    cell = 0;
    assert(Cast(a, Charge, b->Index, 3600) == Success);
    assert(b->Life == 9800 && a->X == x + 3 && a->OldX == a->X);

    // One free tile behind the target allows the shorter push.
    gTower.SetStandAttr(x + 6, y);
    assert(Cast(a, Bash, b->Index, 6299) == Cooldown);
    assert(Cast(a, Bash, b->Index, 6300) == Success);
    assert(b->Life == 9700 && b->X == x + 5);
    gTower.DelStandAttr(x + 6, y);
    assert(Cast(a, Charge, b->Index, 8599) == Cooldown);
    place(b, x + 4, y);
    assert(Cast(a, Charge, b->Index, 8600) == InvalidTarget); // Already adjacent.
    place(b, x + 5, y);
    assert(Cast(a, Charge, b->Index, 8600) == Success);
    assert(a->X == x + 4 && b->Life == 9600);
}

static void verifyProtocol(LPOBJ a, LPOBJ b, int x, int y)
{
    place(a, x, y);
    place(b, x + 6, y);
    a->PaladinSkills = {};
    a->VpPlayer2[0] = {VIEWPORT_WAIT, short(b->Index), OBJECT_USER};
    b->VpPlayer2[0] = {VIEWPORT_WAIT, short(a->Index), OBJECT_USER};
    BYTE packet[] = {0xc1, 6, 0xe9, Charge, BYTE(b->Index >> 8), BYTE(b->Index)};
    frames.clear();
    impact = -1;
    const auto life = b->Life;
    for (int i = 0; i < 6; ++i)
        ProtocolCore(0xe9, packet, i, a->Index, 0, -1);
    assert(frames.empty());
    assert(impact == -1 && b->Life == life);
    ProtocolCore(0xe9, packet, 6, a->Index, 0, -1);
    const std::vector<BYTE> expected = {
        0xc1, 13, 0xe9, Charge, Success, BYTE(a->Index >> 8), BYTE(a->Index),
        packet[4], packet[5], BYTE(x + 5), BYTE(y), BYTE(x + 6), BYTE(y)
    };
    assert(frames.size() == 4);
    assert(impact == 0xA3 && !a->PaladinSkills.striking);
    assert(frames[0].index == a->Index && frames[1].index == b->Index);
    assert(frames[0].bytes == expected && frames[1].bytes == expected);
    assert(frames[2].bytes[2] == 0x11 && frames[3].bytes[2] == 0x11);
    assert(b->Life == life - 100);
    frames.clear();
    impact = -1;
    ProtocolCore(0xe9, packet, 6, a->Index, 0, -1);
    assert(impact == -1 && b->Life == life - 100);
    assert(frames.size() == 1 && frames[0].index == a->Index);
    assert(frames[0].bytes.size() == 13 && frames[0].bytes[4] == Cooldown);
}

static void verifyCombat(LPOBJ a, LPOBJ b)
{
    b->PaladinSkills = {};
    a->PaladinSkills = {};
    assert(Cast(b, Guard, NoTarget, GetTickCount()) == Success);
    const auto life = b->Life;
    const auto pos = b->X;
    assert(Cast(a, Bash, b->Index, GetTickCount()) == Success);
    assert(b->Life == life && b->X == pos);
    assert(impact == 0xA2 && !a->PaladinSkills.striking);

    // Existing skill 47 retains its original route, separate from the E9 charge.
    a->PaladinSkills = {};
    b->PaladinSkills = {};
    b->Life = 10000;
    a->Inventory[1].Clear();
    assert(gSkillManager.CheckSkillRequireWeapon(a, SKILL_IMPALE));
    CSkill impale;
    assert(impale.Set(SKILL_IMPALE, 0));
    impale.m_DamageMin = impale.m_DamageMax = 0;
    assert(gAttack.Attack(a, b, &impale, false, 0, 0));
    assert(b->Life == 9800 && impact == 0);
    a->DBClass = DB_CLASS_BK;
    assert(gAttack.Attack(a, b, &impale, false, 0, 0));
    assert(b->Life == 9700);

    a->DBClass = DB_CLASS_PALADIN;
    a->PaladinSkills.used = 1;
    gObjCharZeroSet(a->Index);
    assert(a->PaladinSkills.used == 0);
}

int main(int argc, char** argv)
{
    assert(argc == 2);
    const std::string root = argv[1];
    gItemManager.Load((root + "/Item/Item.txt").c_str());
    gHackPacketCheck.Load((root + "/Hack/HackPacketCheck.txt").c_str());
    gSkillManager.Load((root + "/Skill/Skill.txt").c_str());
    assert(gTower.Load(root.c_str()));
    gServerInfo.m_GeneralDamageRatePvP = 100;
    gServerInfo.m_DamageRatePvP[CLASS_DK] = 100;
    gServerInfo.m_DamageRateTo[CLASS_DK][CLASS_DK] = 100;
    int x = 0, y = 0;
    for (int j = LiteMaps::Top; j < LiteMaps::Bottom && !x; ++j)
        for (int i = LiteMaps::Left; i <= LiteMaps::Right - 8 && !x; ++i)
            if (clearLane(i, j)) { x = i; y = j; }
    assert(x);
    CombatSoak soak("duel", 1);
    for (int i = 0; i < soak.rounds; ++i) {
        soak.begin();
        auto a = makePlayer(OBJECT_START_USER + 1);
        auto b = makePlayer(OBJECT_START_USER + 2);
        place(a, x, y);
        place(b, x + 2, y);
        verifyGuard(a, b, x, y);
        verifyMovement(a, b, x, y);
        verifyProtocol(a, b, x, y);
        // verifyCombat zeroes the caster slot, including its occupied tile.
        const int ax = a->OldX, ay = a->OldY;
        verifyCombat(a, b);
        gTower.DelStandAttr(ax, ay);
        gTower.DelStandAttr(b->OldX, b->OldY);
        assert(clearLane(x, y));
        soak.end();
    }
    soak.finish();
    std::puts("Passed E9 combat, terrain, PvP, cooldowns, protocol order, slot reset and unmounted skill 47.");
}
