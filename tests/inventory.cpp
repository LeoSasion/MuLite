// Link the release decoder to observable stand-ins for the catalog,
// stat requests, hotbar and character presentation. No game assets needed.
#include "net/PacketInbox.h"
#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>

#define __cdecl
using BYTE = std::uint8_t;
using DWORD = std::uint32_t;
constexpr int ITEM_INFO_SIZE = 7, ITEM_MAX_EX = 8192, MAIN_SCENE = 5;
struct ITEM {
    short Type;
    int Level;
    BYTE before[18], Durability, Option1, special[28];
    DWORD Key;
    BYTE Unknown, byColorState, x, y, Color, Glow;
};
static_assert(sizeof(ITEM) == 68);
struct ITEM_ATTRIBUTE { BYTE Width, Height; };
struct PART { BYTE Glow, Option1; };
struct CHARACTER { PART Weapon[2], BodyPart[6]; BYTE Change; };
struct Machine { BYTE prefix[536]; ITEM gear[12]; } machine;
CHARACTER player;
void* CharacterMachine = &machine;
CHARACTER* Hero = &player;
std::array<ITEM, 64> grid;
BYTE* OffsetInventoryItems = reinterpret_cast<BYTE*>(grid.data());
ITEM_ATTRIBUTE catalog[ITEM_MAX_EX];
int SceneFlag = MAIN_SCENE, DAT_00559c68, DAT_07eaa132, MouseUpdateTime;
int conversions, refreshes, recalcs;
ITEM* AsItem(BYTE* bytes) { return reinterpret_cast<ITEM*>(bytes); }
CHARACTER* AsCharacter(CHARACTER* c) { return c; }
int ItemBehaviorType(int type) { return type; }
ITEM_ATTRIBUTE* ItemAttribute_Base() { return catalog; }
int ItemWire_GetType(const BYTE* p) { return p[0] | ((p[3] & 128) << 1) | ((p[5] & 240) << 5); }
namespace ItemGlow { BYTE Sanitize(int c) { return c <= 24 ? c : 0; } }
void PlayBuffer(int, int, int) {}
void CalculateAll(BYTE*, int, int) { ++recalcs; }

using Image = std::array<ITEM, 76>;
Image image()
{
    Image result;
    std::memcpy(result.data(), machine.gear, sizeof(machine.gear));
    std::memcpy(result.data() + 12, grid.data(), sizeof(grid));
    return result;
}
Image before, observed;
extern "C" void HeroEquipWatchdog(CHARACTER*) { ++refreshes; observed = image(); }
void ItemConvert(ITEM*, int, int)
{
    // A conversion may queue an EB request. Never expose a partial snapshot.
    assert(!std::memcmp(image().data(), before.data(), sizeof(before)));
    ++conversions;
}
#include "inventory.inc"

using Bytes = PacketInbox::Bytes;
struct Record { int slot, type, option = 2, glow = 8, durability = 17; };

static Bytes frame(std::vector<Record> records, bool serial = true)
{
    Bytes raw = serial ? Bytes{0xc4, 0, 0, 73} : Bytes{0xc2, 0, 0};
    raw.insert(raw.end(), {0xf3, 0x10, BYTE(records.size())});
    for (auto r : records) {
        raw.insert(raw.end(), {BYTE(r.slot), BYTE(r.type), 40, BYTE(r.durability),
                   BYTE(((r.type & 256) >> 1) | r.option), 0, BYTE((r.type >> 9) << 4), BYTE(r.glow)});
    }
    raw[1] = BYTE(raw.size() >> 8);
    raw[2] = BYTE(raw.size());
    PacketInbox inbox;
    Bytes packet;
    bool wasSerial;
    assert(inbox.Split(raw) && inbox.Pop(packet, wasSerial) && serial == wasSerial);
    return packet;
}

static void receive(const Bytes& packet, bool valid)
{
    before = image();
    const auto prior = player;
    const int hotkey = DAT_00559c68;
    conversions = refreshes = recalcs = 0;
    Recv_Inventory(packet.data(), int(packet.size()));
    if (valid) {
        assert(refreshes == 1 && conversions == packet[packet[0] == 0xc2 ? 5 : 4]);
        assert(!std::memcmp(image().data(), observed.data(), sizeof(observed)));
    } else {
        assert(!std::memcmp(image().data(), before.data(), sizeof(before)));
        assert(!std::memcmp(&prior, &player, sizeof(player)) && hotkey == DAT_00559c68);
        assert(!conversions && !refreshes && !recalcs);
    }
}

int main()
{
    catalog[12] = {2, 3};
    catalog[468] = catalog[457] = catalog[8191] = {1, 1};
    const std::vector<Record> mixed{{0,12}, {2,12}, {12,12}, {75,468}, {67,457}, {60,8191}};
    receive(frame(mixed), true);
    assert(machine.gear[0].Type == 12 && player.BodyPart[1].Glow == 8);
    assert(grid[0].Key == 1 && grid[17].Type == 12 && !grid[17].Key);
    assert(grid[48].Type == 8191 && grid[18].Type == -1 && DAT_00559c68 == 468);
    assert(Item_FindQuickSlotByCategory(2) == 63);
    receive(frame(mixed, false), true);
    assert(recalcs == 0);
    auto changed = mixed;
    changed[2].slot = 58; // lower right 2 x 3
    changed[3].slot = 69;
    changed[4].slot = 61;
    changed[1].glow = 24;
    changed[0].option = 4;
    receive(frame(changed), true);
    assert(recalcs == 1 && player.BodyPart[1].Glow == 24 && player.Weapon[0].Option1 == 4);
    assert(grid[0].Type == -1 && grid[63].Type == 12 && grid[63].x == 6 && grid[63].y == 5);

    changed[0].durability--;
    receive(frame(changed), true);
    assert(recalcs == 1 && machine.gear[0].Durability == 16);
    changed[1].glow = 25;
    receive(frame(changed), true);
    assert(!recalcs && !player.BodyPart[1].Glow);

    for (const auto& bad : std::vector<std::vector<Record>>{
            {{0,12},{76,468}}, {{2,12},{2,457}}, {{12,12},{29,468}}, {{29,468},{12,12}},
            {{12,468},{12,457}}, {{19,12}}, {{60,12}}, {{12,345}}, {{0,12},{255,457}}})
        receive(frame(bad), false);
    auto malformed = frame(mixed);
    malformed[4]--;
    receive(malformed, false);
    malformed = frame(mixed, false);
    malformed[5]++;
    receive(malformed, false);
    malformed = frame(mixed);
    while (!malformed.empty()) {
        malformed.pop_back();
        receive(malformed, false);
    }
    std::vector<Record> full;
    for (int i = 0; i < 76; ++i) full.push_back({i, 457});
    const auto large = frame(full);
    assert(large.size() == 613 && large[1] == BYTE(613));
    receive(large, true);
    assert(machine.gear[11].Type == 457 && grid.back().Type == 457 && DAT_00559c68 == 457);
    full.push_back({0, 12});
    receive(frame(full), false);
    receive(frame({}), true);
    for (auto& item : image()) assert(item.Type == -1);
    assert(DAT_00559c68 == 456 && !player.Weapon[0].Glow && !player.BodyPart[1].Glow);
    std::puts("PASS inventory snapshots, wrapped C4, C2, equipment refresh and invalid packet rollback");
}
