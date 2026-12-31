// Compare the real cleanup with the old pointer-equality semantics. No access
// through joint.Target should be needed, including for interior/foreign pointers.
#include "stdafx.h"
#include "render/effects/JointTypes.h"
#include "ui/hud/HealthBar.h"
#include <cassert>
#include <cstdio>
#include <random>

static CHARACTER allocation[529]{};
static CHARACTER* slots;
static OBJECT foreign{};
std::uintptr_t CharactersClient;
JOINT Joints[kJointPoolSize]{};
OBJECT Butterfles[10]{};
CHealthBar gHealthBar;
static int health, cloth, party;
void CHealthBar::Clear() { ++health; }
void DeleteCloth(CHARACTER* c, OBJECT* o, PART_t* part)
{
    assert(health == 1 && !party && c == slots + cloth && o == &c->Object && !part);
    ++cloth;
}
void Party_RefreshViewportLinks() { assert(health == 1 && cloth == 400); ++party; }

static std::mt19937 random32(0x279a);
static OBJECT* target(unsigned choice)
{
    switch (choice) {
    case 0: return nullptr;
    case 1: return &foreign;
    case 2: return &slots[400].Object; // extra allocated slot outside viewport
    case 3: return reinterpret_cast<OBJECT*>(reinterpret_cast<BYTE*>(slots) + 1);
    case 4: return &slots[0].Object;
    case 5: return &slots[399].Object;
    case 6: return &slots[1].Object;
    case 7: return &slots[2].Object;
    case 8: return &slots[3].Object;
    case 9: return &Butterfles[0];
    case 10: return &allocation[0].Object; // below the viewport for nonzero offsets
    default: return &slots[random32() % 400].Object;
    }
}
static void exercise(int keepKey, int offset)
{
    slots = allocation + offset;
    CharactersClient = reinterpret_cast<std::uintptr_t>(slots);
    slots[400].Object.Live = 1;
    BYTE alive[400], effects[kJointPoolSize], bugs[10];
    for (int i = 0; i < 400; ++i) {
        auto& c = slots[i];
        c.Key = (WORD)random32();
        c.Object.Live = random32() % 2;
        if (i == 1) c.Key = 0xffff;
        if (i == 2 || i == 3) c.Key = (WORD)keepKey;
        if (i == 0 || i == 3) c.Object.Live = 0;
        if (i == 1 || i == 2 || i == 399) c.Object.Live = 1;
        alive[i] = c.Object.Live;
    }
    for (int i = 0; i < kJointPoolSize; ++i) {
        auto& j = Joints[i];
        j.Type = (i < 11 || random32() % 3) ? 266 : 1250;
        j.SubType = (i < 11 || random32() % 3) ? 0 : 4;
        j.Target = target(i < 11 ? i : random32() % 40);
        j.Live = effects[i] = i < 11 ? 1 : random32() % 2;
    }
    for (int i = 0; i < 10; ++i) {
        auto& bug = Butterfles[i];
        bug.Owner = target(i);
        bug.Live = bugs[i] = i != 8;
    }

    // Previous code scans all joints per slot, even slots that were removed.
    for (int i = 0; i < 400; ++i) {
        const auto& c = slots[i];
        if (keepKey == -1 || (short)c.Key != (short)keepKey) {
            for (int j = 0; j < kJointPoolSize; ++j) {
                auto& joint = Joints[j];
                if (effects[j] && joint.Type == 266 && joint.SubType == 0 && joint.Target == &c.Object)
                    effects[j] = 0;
            }
        }
        if (alive[i] && (short)c.Key != (short)keepKey) {
            alive[i] = 0;
            for (int j = 0; j < 10; ++j) if (Butterfles[j].Owner == &c.Object) bugs[j] = 0;
        }
    }
    health = cloth = party = 0;
    ClearCharacters(keepKey);
    assert(health == 1 && cloth == 400 && party == 1 && slots[400].Object.Live);
    for (int i = 0; i < 400; ++i) assert(slots[i].Object.Live == alive[i]);
    for (int j = 0; j < kJointPoolSize; ++j) assert(Joints[j].Live == effects[j]);
    for (int j = 0; j < 10; ++j) assert(Butterfles[j].Live == bugs[j]);
}

int main()
{
    for (int offset : {0, 1, 63, 127})
        for (int key : {-1, 0, 17, 32768, 65535, 65537})
            exercise(key, offset);
    std::puts("PASS 24 viewport resets, 400 slots, 2000 joints, all owners and cleanup callbacks");
}
