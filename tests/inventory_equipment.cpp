#include "stdafx.h"
#include "assets/data/ContentCatalog.h"
#include "game/item/ItemServerInfo.h"
#include "net/Recv/NetRecv.h"
#include <cassert>
#include <cstdio>

static CHARACTER hero{};
static ITEM_ATTRIBUTE catalog[ITEM_MAX_EX]{};
alignas(4) static BYTE machine[0x584]{};
void* CharacterMachine = machine;
void* CharacterAttribute = machine;
char* Hero = reinterpret_cast<char*>(&hero);
BYTE OffsetInventoryItems[64 * sizeof(ITEM)]{};
int SceneFlag = MAIN_SCENE;
int DAT_00559c68;
std::uintptr_t DAT_055c9e44 = reinterpret_cast<std::uintptr_t>(catalog);
std::uintptr_t DAT_07d78068 = DAT_055c9e44;
CContentCatalog gContentCatalog;
int CContentCatalog::GetItemBehavior(int type) const { return type; }
int CContentCatalog::GetItemSlot(int) const { return -1; }
int CContentCatalog::GetItemSkill(int) const { return -1; }
const CatalogWing* CContentCatalog::GetItemWing(int) const { return nullptr; }

static int rebuilds, animations, recalcs, conversions;
extern "C" void DbgLogPublic(const char*) {}
void ItemServerInfo::Apply(ITEM* item) { assert(item->Type >= 0); ++conversions; }
void SetCharacterClass(CHARACTER* c) { assert(c == &hero); ++rebuilds; }
void Character_UpdateEquipSlotAnimations(CHARACTER* c) { assert(c == &hero); ++animations; }
int CalculateAll(BYTE* m, int, int) { assert(m == machine); return ++recalcs; }

int main()
{
    BYTE wire[ITEM_INFO_SIZE]{};
    for (int type = 0; type < ITEM_MAX_EX; ++type) {
        ItemWire_SetType(wire, type);
        assert(ItemWire_GetType(wire) == type);
    }
    memset(wire, 0xff, sizeof(wire));
    assert(ItemWire_GetType(wire) == ITEM_MAX_EX - 1);
    const int types[] = {0, 192, 224, 256, 288, 320, 352, 384, 416, 428, 424, 425, 468};
    BYTE packet[5 + 13 * (1 + ITEM_INFO_SIZE)] = {0xc1, sizeof(packet), 0xf3, 0x10, 13};
    auto at = [&](int i) { return packet + 5 + i * (1 + ITEM_INFO_SIZE) + 1; };
    auto send = [&]() { Recv_Inventory(packet, sizeof(packet)); };
    auto* gear = AsItem(machine + 536);
    auto* bag = AsItem(OffsetInventoryItems);
    for (int i = 0; i < 13; ++i) {
        catalog[types[i]].Width = (i < 12 ? 3 : 1);
        catalog[types[i]].Height = (i < 12 ? 4 : 1);
        auto* item = at(i);
        item[-1] = i;
        ItemWire_SetType(item, types[i]);
        item[1] = 8;
        item[2] = 20;
        item[6] = 5;
    }
    send();
    assert(conversions == 13 && rebuilds == 1 && animations == 1 && !recalcs);
    assert(DAT_00559c68 == 468 && bag->Type == 468);
    for (int i = 0; i < 12; ++i)
        assert(gear[i].Type == types[i] && gear[i].Key == 1 && gear[i].Glow == 5);
    send();
    assert(conversions == 26 && rebuilds == 1 && animations == 1 && !recalcs);
    for (int i = 7; i < 12; ++i) {
        at(i)[3] ^= 1;
        send();
        assert(gear[i].Option1 == at(i)[3] && recalcs == 3 * (i - 7) + 1);
        ++at(i)[2];
        send();
        assert(gear[i].Durability == 21 && recalcs == 3 * (i - 7) + 2);
        ++at(i)[4];
        send();
        assert(gear[i].byColorState == 1 && recalcs == 3 * (i - 7) + 3);
    }
    assert(rebuilds == 1 && animations == 1);
    hero.Change = 1;
    at(7)[3] ^= 2;
    send();
    assert(recalcs == 15 && rebuilds == 1);
    hero.Change = 0;
    at(11)[1] += 8;
    send();
    assert(gear[11].Level == 16 && rebuilds == 2 && animations == 2 && recalcs == 15);
    at(1)[6] = at(6)[6] = 24;
    send();
    assert(hero.Weapon[1].Glow == 24 && hero.BodyPart[5].Glow == 24);
    assert(rebuilds == 2 && recalcs == 15);

    // An absent catalog entry must not partially commit the previous records.
    const int before = conversions;
    at(0)[1] = 0;
    for (int missing : {0xff, ITEM_MAX_EX - 1}) {
        ItemWire_SetType(at(12), missing);
        send();
        assert(conversions == before && rebuilds == 2 && recalcs == 15);
        assert(gear[0].Level == 8 && bag->Type == 468 && DAT_00559c68 == 468);
    }
    catalog[ITEM_MAX_EX - 1].Width = catalog[ITEM_MAX_EX - 1].Height = 1;
    send();
    assert(bag->Type == ITEM_MAX_EX - 1 && gear[0].Level == 0 && rebuilds == 3);
    BYTE empty[] = {0xc1, 5, 0xf3, 0x10, 0};
    Recv_Inventory(empty, sizeof(empty));
    assert(rebuilds == 4 && animations == 4 && recalcs == 15 && DAT_00559c68 == 456);
    for (int i = 0; i < 12; ++i) assert(gear[i].Type == -1);
    for (int i = 0; i < 64; ++i) assert(bag[i].Type == -1);
    Recv_Inventory(empty, sizeof(empty));
    assert(rebuilds == 4 && animations == 4 && recalcs == 15);
    std::puts("PASS F3:10 8192 wire IDs, 12 slots, observer, stats, invalid catalog, empty snapshot");
}
