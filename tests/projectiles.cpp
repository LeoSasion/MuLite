// Observe launches without initializing graphics or audio. Equipment comes
// from the local item slots or the remote character's vanilla model IDs.
#include "stdafx.h"
#include "assets/data/ContentCatalog.h"
#include "game/item/ArenaSupplies.h"
#include "game/item/ItemGlow.h"
#include <cassert>

namespace {
alignas(ITEM) BYTE machine[0x584]{};
CHARACTER player{}, other{};
int expectedEffect, expectedTint, launches, expectedGlow;
}
char* Hero = reinterpret_cast<char*>(&player);
void* CharacterMachine = machine;
DWORD CurrentSkill;
CContentCatalog gContentCatalog;
int CContentCatalog::GetItemBehavior(int type) const { return type; }
HRESULT PlayBuffer(int, const OBJECT*, BOOL) { return 0; }
void PartObjectColor(int model, float, float, float* rgb, char)
{
    assert(model == expectedTint && ItemGlow::Current() == expectedGlow);
    rgb[0] = 0.5f;
}
float* CreateEffect(int effect, float*, float*, float* light, float*, float*, float*, float*, BYTE)
{
    assert(effect == expectedEffect && ArenaSupplies::tintModel == expectedTint);
    assert(light[0] == (expectedTint < 0 ? 0.f : 0.5f));
    ++launches;
    return nullptr;
}

int main()
{
    struct Weapon { int slot, index, effect; };
    constexpr Weapon weapons[] = {
        {1, 0, MODEL_ARROW}, {1, 1, MODEL_ARROW}, {1, 2, MODEL_ARROW_V},
        {1, 3, MODEL_ARROW}, {1, 4, MODEL_ARROW}, {0, 8, MODEL_ARROW_STEEL},
        {0, 9, MODEL_ARROW_STEEL}, {0, 10, MODEL_ARROW_SAW}, {0, 11, MODEL_ARROW_LASER},
        {0, 12, MODEL_ARROW_THUNDER},
        {1, 5, MODEL_ARROW}, {1, 6, MODEL_ARROW_NATURE}, {0, 13, MODEL_ARROW_WING},
        {0, 14, MODEL_ARROW_BOMB}, {0, 16, MODEL_ARROW_DOUBLE}, {1, 17, 0xF3},
        {0, 18, MODEL_ARROW_DOUBLE}, {0, -1, -1},
    };
    struct Shot { int key, skill, count; };
    constexpr Shot shots[] = {{0, 0, 1}, {24, 1, 3}, {24, 2, 5}, {51, 1, 1}, {52, 2, 1}};
    for (auto* c : {&player, &other}) {
        for (const auto& weapon : weapons) {
            for (int style : {0,1,2,3}) {
                const int glow = (style & 1) ? 2 : 0;
                expectedGlow = glow;
                const int level = (style & 2) ? 7 : 0;
                auto* gear = AsItem(machine + 536);
                gear[0].Type = gear[1].Type = -1;
                c->Weapon[0].Type = c->Weapon[1].Type = -1;
                const int hand = weapon.slot;
                const int kind = 4 * 32 + weapon.index;
                const int model = ITEM_MODEL_BASE + kind;
                expectedEffect = weapon.effect;
                expectedTint = glow || level ? model : -1;
                if (weapon.index >= 0) {
                    assert(ArenaSupplies::Ammo(hand, kind) > 0);
                    if (c == &player) {
                        gear[hand].Type = kind;
                        gear[hand].Glow = glow;
                        gear[hand].Level = level << 3;
                    } else {
                        c->Weapon[hand].Type = model;
                        c->Weapon[hand].Glow = glow;
                        c->Weapon[hand].Level = level;
                    }
                }
                for (const auto& shot : shots) {
                    launches = 0;
                    c->Object.Angle[2] = 75.0f;
                    CreateArrows(intptr_t(c), intptr_t(&c->Object), 0, 0, shot.skill, shot.key);
                    assert(launches == (weapon.index < 0 ? 0 : shot.count));
                    assert(c->Object.Angle[2] == 75.0f && !c->Object.Light[0]);
                    assert(ArenaSupplies::tintModel == -1 && !ItemGlow::Current());
                }
            }
        }
    }
    puts("PASS bow and crossbow launch dispatch, local and remote weapons, glow isolation, 720 cases");
}
