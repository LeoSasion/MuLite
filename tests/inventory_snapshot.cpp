// Exercise the actual F3:10 receiver without opening a socket or a graphics context.
#include "stdafx.h"
#include "assets/data/ContentCatalog.h"
#include "net/Recv/NetRecv.h"
#include "net/PacketInbox.h"
#include <cassert>

namespace {
using Bytes = PacketInbox::Bytes;
ITEM_ATTRIBUTE attrs[ITEM_MAX_EX]{};
alignas(ITEM) BYTE machine[0x584]{};
CHARACTER player{};
int conversions, refreshes;
}
int SceneFlag = MAIN_SCENE;
char* Hero = reinterpret_cast<char*>(&player);
void* CharacterMachine = machine;
std::uintptr_t DAT_055c9e44 = reinterpret_cast<std::uintptr_t>(attrs);
std::uintptr_t DAT_07d78068 = DAT_055c9e44;
alignas(ITEM) BYTE OffsetInventoryItems[64 * sizeof(ITEM)]{};
int DAT_00559c68;
CContentCatalog gContentCatalog;
int CContentCatalog::GetItemBehavior(int type) const { return type; }
int CalculateAll(BYTE*, int, int) { return 0; }
void ItemConvert(ITEM* item, int, int) { ++conversions; item->Color = 3; }
extern "C" void HeroEquipWatchdog(CHARACTER*) { ++refreshes; }

static void Add(Bytes& msg, BYTE slot, int type)
{
    ++msg[msg[0] == 0xC2 ? 5 : 4];
    msg.push_back(slot);
    BYTE item[ITEM_INFO_SIZE]{};
    ItemWire_SetType(item, type);
    item[2] = 9;
    msg.insert(msg.end(), item, item + sizeof(item));
    if (msg[0] == 0xC2) {
        msg[1] = msg.size() >> 8;
        msg[2] = msg.size();
    } else msg[1] = msg.size();
}

static void Reject(const Bytes& msg)
{
    BYTE bag[sizeof(OffsetInventoryItems)], gear[12 * sizeof(ITEM)];
    memcpy(bag, OffsetInventoryItems, sizeof(bag));
    memcpy(gear, machine + 536, sizeof(gear));
    const int before = conversions, calls = refreshes, quick = DAT_00559c68;
    Recv_Inventory(msg.data(), (int)msg.size());
    assert(!memcmp(bag, OffsetInventoryItems, sizeof(bag)));
    assert(!memcmp(gear, machine + 536, sizeof(gear)));
    assert(conversions == before && refreshes == calls && DAT_00559c68 == quick);
}

int main()
{
    const Bytes empty{0xC1, 5, 0xF3, 0x10, 0};
    auto* gear = AsItem(machine + 536);
    auto* grid = AsItem(OffsetInventoryItems);
    attrs[9].Width = attrs[9].Height = 2;
    attrs[468].Width = attrs[468].Height = 1;
    attrs[767].Width = attrs[767].Height = 1;
    auto good = empty;
    Add(good, 11, 9); // gear occupies one slot, even for a large item
    Add(good, 66, 9); // bottom right 2x2
    Add(good, 12, 468);
    Recv_Inventory(good.data(), (int)good.size());
    assert(gear[11].Type == 9 && gear[11].x == 11 && gear[11].y == 0);
    assert(grid[54].Key == 1 && !grid[63].Key && grid[63].Type == 9);
    assert(grid[63].x == 6 && grid[63].y == 6 && DAT_00559c68 == 468);
    assert(gear[11].Color == 0 && grid[63].Color == 3);
    for (int pos = 0; pos < 4; ++pos) {
        auto wrongHeader = empty;
        wrongHeader[pos] = 0;
        Reject(wrongHeader);
    }
    auto truncated = good;
    truncated.pop_back();
    Reject(truncated);
    for (int slot : {12, 11, 67, 74, 75, 76, 255}) {
        auto bad = good;
        Add(bad, slot, 9);
        Reject(bad);
    }
    for (int slot : {19, 68}) {
        auto bad = empty;
        Add(bad, slot, 9); // right or bottom edge without overlap
        Reject(bad);
    }
    auto unknown = empty;
    Add(unknown, 12, 1800);
    Reject(unknown);
    auto extra = good;
    extra.push_back(0);
    extra[1] = extra.size();
    Reject(extra);
    assert(conversions == 3 && refreshes == 1);

    // C2 and the wrapped one-byte length produced by PacketInbox for C4.
    Bytes full{0xC2, 0, 6, 0xF3, 0x10, 0};
    for (int slot = 0; slot < 76; ++slot) Add(full, slot, 767);
    Recv_Inventory(full.data(), (int)full.size());
    assert(gear[0].Type == 767 && grid[63].Type == 767);
    full[0] = 0xC4;
    full.insert(full.begin() + 3, 1);
    full[2] = full.size();
    PacketInbox inbox;
    Bytes frame;
    bool serial = false;
    assert(inbox.Split(full) && inbox.Pop(frame, serial) && serial && frame.size() == 613);
    Recv_Inventory(frame.data(), (int)frame.size());
    assert(conversions == 155 && refreshes == 3);
    auto potion = empty;
    Add(potion, 12, 468);
    Recv_Inventory(potion.data(), (int)potion.size());
    assert(DAT_00559c68 == 468);
    Recv_Inventory(empty.data(), (int)empty.size());
    assert(DAT_00559c68 == 456 && refreshes == 5);
    for (int i = 0; i < 64; ++i) assert(grid[i].Type == -1);
    for (int i = 0; i < 12; ++i) assert(gear[i].Type == -1);
    puts("PASS F3:10 atomic inventory, 2x2 edge, C2/C4, empty snapshot");
}
