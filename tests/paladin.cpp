// Run against a prepared GameServer build and pass Data/Item/Item.txt.
// Link the GameServer target objects except GameServerLinux.cpp (main)
// and Arena.cpp (included here to exercise the private card routine).
// No socket is opened. The actor is offline and its viewport is empty.
#include "net/Protocol/ProtocolVersion.h"
#include "net/Protocol/GameServerProtocol.h"
#include "ui/arena/ArenaProtocol.h"
constexpr int ClientVersion = MU_PROTOCOL_VERSION;
#include "game/entity/PaladinMotion.h"
#include "Arena.cpp"
#include "Protocol.h"
#include <cassert>
#include <cstdio>

static_assert(ClientVersion == MU_PROTOCOL_VERSION && ClientVersion == 21);
static_assert(offsetof(PMSG_CHARACTER_INFO_SEND, Appearance) ==
              offsetof(Proto::PMSG_CHARACTER_INFO_SEND, Appearance));
static_assert(offsetof(PMSG_CHARACTER_INFO_SEND, Stats) == sizeof(Proto::PMSG_CHARACTER_INFO_SEND));
static_assert(offsetof(PMSG_VIEWPORT_PLAYER, Appearance) == sizeof(PMSG_VIEWPORT_PLAYER) - 2);
static_assert(GuestRole::Paladin == RoleCard::Paladin);
static_assert(MAX_CLASS == 4 && GuestRole::ClassByte(GuestRole::Paladin) == 9);

static CItem bag[INVENTORY_SIZE];
static BYTE cells[INVENTORY_SIZE];
static VIEWPORT_STRUCT observers[MAX_VIEWPORT];

static CItem makeItem(int id)
{
    CItem gear;
    gear.m_Serial = Arena::NextSerial();
    gear.m_Durability = 10;
    gear.Convert(id, 0, 0, 0, 0);
    assert(gear.IsItem() && gear.GetKind() >= 0);
    return gear;
}

static void verifyHands(OBJECTSTRUCT& p)
{
    p.DBClass = DB_CLASS_PALADIN;
    p.Class = CLASS_DK;
    p.ChangeUp = RoleCard::Advancement(p.DBClass);
    p.Level = 400;
    p.Strength = p.Vitality = p.Energy = p.Dexterity = 2000;
    const int index = p.Index;
    auto can = [&](CItem& item, int hand) {
        return gItemManager.CheckItemMoveToInventory(&p, &item, hand);
    };
    auto add = [&](CItem item, int slot) {
        return gItemManager.InventoryAddItem(index, item, slot) == slot;
    };
    auto move = [&](int src, int dst) {
        return gItemManager.MoveItemToInventoryFromInventory(&p, src, dst, 0) == 0;
    };
    auto reset = [&] {
        for (auto& item : bag) item.Clear();
        std::memset(cells, 0xff, sizeof cells);
    };
    auto sword = makeItem(GET_ITEM(0, 14));
    auto heavy = makeItem(GET_ITEM(0, 17));
    auto shield = makeItem(GET_ITEM(6, 5));
    auto bow = makeItem(GET_ITEM(4, 5));
    auto staff = makeItem(GET_ITEM(5, 5));
    auto custom = makeItem(GET_ITEM(0, 32));
    assert(!sword.m_TwoHand && heavy.m_TwoHand);
    assert(custom.GetKind() == GET_ITEM(0, 20));
    reset();
    std::vector<CItem> weapons, shields;
    for (const auto& [id, info] : gItemManager.GetInfoMap()) {
        CItem item = makeItem(id);
        const int kind = item.GetKind();
        const int section = GET_ITEM_SECTION(kind);
        const bool eligible = info.RequireClass[CLASS_DK] > 0 && info.RequireClass[CLASS_DK] <= 2;
        const bool right = eligible && (section < 4 || section == 5);
        const bool left = eligible && section == 6;
        assert(can(item, 0) == right && can(item, 1) == left);
        assert(add(item, 0) == right);
        reset();
        assert(add(item, 1) == left);
        reset();
        if (right) weapons.push_back(item);
        if (left) shields.push_back(item);
    }
    assert(!weapons.empty() && !shields.empty());
    std::printf("Tested all %zu items in each hand, %zu weapons x %zu shields in both orders.\n",
                gItemManager.GetInfoMap().size(), weapons.size(), shields.size());
    for (auto item : weapons) for (auto offhand : shields) {
        for (bool shieldFirst : {false, true}) {
            reset();
            assert(add(item, 12) && add(offhand, 16));
            assert(!move(12, 1) && !move(16, 0));
            assert(!add(item, 1) && !add(offhand, 0));
            if (shieldFirst) { assert(move(16, 1)); assert(move(12, 0)); }
            else { assert(move(12, 0)); assert(move(16, 1)); }
            assert(bag[0].m_Serial == item.m_Serial && bag[1].m_Serial == offhand.m_Serial);
            assert(p.CharSet[1] == item.GetKind() && p.CharSet[2] == offhand.GetKind());
            assert(!move(0, 1) && !move(1, 0));
            assert(move(0, 12) && !move(1, 0) && move(1, 16));
            assert(!bag[0].IsItem() && !bag[1].IsItem());
            reset();
            // Direct insertion is also used by CharacterInfoSet on restore.
            assert(add(item, 0) && add(offhand, 1));
        }
    }
    reset();
    assert(!can(bow, 0) && !can(bow, 1) && !can(staff, 0));
    assert(!add(bow, 0) && !add(staff, 0));
    const int strength = p.Strength;
    p.Strength = 0;
    assert(!can(heavy, 0));
    p.Strength = strength;
    // Ordinary knights and gladiators retain dual wield and the two-hand lock.
    for (int db : {DB_CLASS_BK, DB_CLASS_MG}) {
        reset();
        p.DBClass = db;
        p.Class = db / 16;
        p.ChangeUp = RoleCard::Advancement(db);
        assert(add(sword, 0) && can(sword, 1));
        reset();
        auto both = makeItem(GET_ITEM(0, 12));
        assert(add(both, 0) && !can(shield, 1));
        reset();
        assert(add(shield, 1) && !can(both, 0));
    }
    reset();
    p.DBClass = DB_CLASS_ME;
    p.Class = CLASS_FE;
    p.ChangeUp = 1;
    assert(can(bow, 1) && !can(bow, 0));
    assert(add(bow, 1) && !can(sword, 0));
    reset();
    p.DBClass = DB_CLASS_SM;
    p.Class = CLASS_DW;
    assert(can(staff, 0) && !can(staff, 1));
    reset();
}

static void verifyMotion()
{
    using namespace PaladinMotion;
    static_assert(GuardTrack(4) == 3 && GuardTrack(79) == 15 && GuardTrack(25) == 23);
    static_assert(GuardTrack(39) == 35 && GuardTrack(40) == 36 && GuardTrack(99) == 99);
    assert(Sample(4, 0, 1).guard == 0 && Sample(4, 0, 9).guard < 0);
    assert(Sample(23, 1, 9).lean > Sample(15, 1, 9).lean);
    assert(Sample(35, 2, 9).twist * Sample(36, 2, 9).twist < 0);
    // The five classic skills keep their original keys. On foot only
    // Impale's elevated mounted base is replaced by MU's standing track.
    for (int native : {61, 62, 63, 66, 67}) {
        assert(Sample(native, 3, 9).guard == 0);
        for (int bone = 0; bone <= 42; ++bone) {
            assert(Track(native, bone, true) == native);
            assert(Track(native, bone, false) == ((native == 66 && bone <= 15) ? 3 : native));
        }
    }
    for (int op = 4; op <= 8; ++op)
        assert(!PaladinMotion::Skill(op, .5f).weight);
    for (int op = 1; op <= 3; ++op) {
        bool moved = false;
        for (int frame = 0; frame <= 100; ++frame) {
            const auto pose = PaladinMotion::Skill(op, frame / 100.f);
            assert(pose.weight >= 0 && pose.weight <= 1);
            for (int bone = 0; bone <= 42; ++bone) {
                float q[4] = {0, 0, 0, 1};
                ApplySkill(pose, bone, q);
                const float diff = std::abs(q[0]) + std::abs(q[1]) + std::abs(q[2]);
                const float norm = q[0]*q[0] + q[1]*q[1] + q[2]*q[2] + q[3]*q[3];
                assert(std::abs(norm - 1.f) < 1.e-5f);
                if (!frame || frame == 100) assert(!diff && q[3] == 1 && !pose.roll);
                if (bone == 36 && diff > .01f) moved = true;
            }
        }
        assert(moved);
    }
    assert(PaladinMotion::Skill(3, .4f).run > .99f);
    assert(!PaladinMotion::Skill(4, .4f).run);
    for (int action = 0; action < 100; ++action) {
        for (int frame = 0; frame < 9; ++frame) {
            const Pose p = Sample(action, frame, 9);
            for (int bone = 0; bone <= 42; ++bone) {
                float q[4] = {.5f, .5f, .5f, .5f};
                Apply(p, bone, q);
                const float norm = q[0]*q[0] + q[1]*q[1] + q[2]*q[2] + q[3]*q[3];
                assert(std::abs(norm - 1.f) < 1.e-5f);
                if (bone < 17 || bone > 36)
                    for (float part : q) assert(part == .5f);
            }
        }
    }
}

static void verifyPackets()
{
    namespace A = ArenaProtocol;
    BYTE wire[A::QuoteSize] = {0xc1, A::QuoteSize, 0xe6, A::Emissary, A::Switched,
                               1, CLASS_DK, GuestRole::Paladin, A::Empty};
    wire[34] = 30;
    wire[35] = 90;
    A::Reply q{};
    assert(A::Reply::Decode(wire, sizeof(wire), q));
    assert(q.classes[q.active] == GuestRole::Paladin);
    assert(q.price(A::Buy, GuestRole::Paladin) == q.price(A::Buy, CLASS_DK));
    assert(q.price(A::Buy, CLASS_MG) == 90);
    assert(!A::Reply::Decode(wire, sizeof(wire)-1, q));
    for (int i = 0; i < 256; ++i) {
        wire[7] = BYTE(i);
        assert(A::Reply::Decode(wire, sizeof(wire), q) == (i < 5));
        assert(GuestRole::Valid(i) == RoleCard::Valid(i));
        assert(GuestRole::Appearance(9, i) == (i == 4 ? 4 : 0));
        assert(GuestRole::Appearance(3, i) == 0);
    }
    const auto buy = A::Request(A::Buy, 1, GuestRole::Paladin, 1234);
    assert(buy.size() == 10 && buy[3] == Arena::Buy && buy[4] == 1 && buy[5] == 4);
}

int main(int argc, char** argv)
{
    assert(argc == 2);
    gItemManager.Load(argv[1]);
    assert(gItemManager.GetInfoMap().size() == 224);
    verifyPackets();
    verifyMotion();
    using namespace GuestSession;
    for (int i=0; i<MAX_CLASS; ++i) gDefaultClassInfo.m_DefaultClassInfo[i].Strength = 20 + i;
    constexpr char token[] = "test-slot-000001";
    OBJECTSTRUCT p{};
    p.Index = 9001;
    p.Inventory = bag;
    p.Socket = INVALID_SOCKET;
    p.InventoryMap = cells;
    p.VpPlayer2 = observers;
    gObj.objects[p.Index] = &p;
    verifyHands(p);
    p.DBClass = DB_CLASS_BK;
    p.Class = CLASS_DK;
    p.ChangeUp = 1;
    BYTE base = 255;
    assert(Acquire(p.Index, token, 234, CLASS_DK, p.Account, base));
    assert(base == CLASS_DK);
    std::memcpy(p.Name, p.Account, sizeof(p.Account));
    auto& v = *online.at(p.Index);
    GuestSnapshot knight{};
    assert(Restore(knight, p.Index, p.Name));
    knight.Class = CObjectManager::PvpClass(knight.Class);
    assert(knight.Class == DB_CLASS_BK && RoleCard::Appearance(knight.Class) == 0);
    assert(Save(p.Index, knight));
    const auto funds = v.points;
    assert(Arena::Card(&p, Arena::Buy, 1, 5) == Arena::InvalidItem);
    assert(Arena::Card(&p, Arena::Buy, 0, RoleCard::Paladin) == Arena::InvalidItem);
    assert(v.points == funds);
    assert(Arena::Card(&p, Arena::Buy, 1, RoleCard::Paladin) == Arena::Done);
    assert(v.points + Arena::rules.ordinary == funds);
    assert(v.classes[0] == CLASS_DK && v.classes[1] == RoleCard::Paladin);
    assert(v.saved[0] && v.saved[1] && v.saved[0] != v.saved[1]);
    v.active = 1;
    GuestSnapshot paladin{};
    assert(Restore(paladin, p.Index, p.Name));
    assert(paladin.Strength == knight.Strength);
    assert(CObjectManager::PvpClass(paladin.Class) == DB_CLASS_PALADIN);
    assert(paladin.Class / 16 == CLASS_DK);
    assert(RoleCard::Advancement(paladin.Class) == RoleCard::Advancement(knight.Class));
    assert(RoleCard::Appearance(paladin.Class) == GuestRole::Paladin);
    assert(!Save(p.Index, knight));
    paladin.Inventory[0].index = GET_ITEM(0, 17);
    paladin.Inventory[0].serial = 781;
    paladin.Inventory[1].index = GET_ITEM(6, 5);
    paladin.Inventory[1].serial = 782;
    assert(Save(p.Index, paladin));
    Release(p.Index);
    gObj.objects[p.Index] = nullptr;
    p.Index = 9002;
    gObj.objects[p.Index] = &p;
    assert(Acquire(p.Index, token, 333, CLASS_FE, p.Account, base));
    assert(base == CLASS_DK && v.active == 1);
    assert(Restore(paladin, p.Index, p.Name) && paladin.Class == DB_CLASS_PALADIN);
    assert(paladin.Inventory[0].serial == 781 && v.saved[0]->Inventory[0].serial == 0);
    v.active = 0;
    assert(!Save(p.Index, paladin));
    bag[12].m_Index = 3;
    assert(Arena::Card(&p, Arena::Extract, 1, 12) == Arena::Full);
    assert(v.saved[1] && ArenaCards::sealed.empty());
    assert(Arena::Card(&p, Arena::Extract, 1, 13) == Arena::Done);
    assert(!v.saved[1] && v.classes[1] == 255 && bag[13].m_Level == RoleCard::Paladin);
    bag[13].m_Level = CLASS_DK;
    assert(Arena::Card(&p, Arena::Install, 2, 13) == Arena::InvalidItem);
    bag[13].m_Level = RoleCard::Paladin;
    assert(Arena::Card(&p, Arena::Install, 2, 13) == Arena::Done);
    assert(v.saved[2]->Inventory[0].serial == 781 && v.classes[2] == RoleCard::Paladin);
    assert(v.saved[0]->Class == DB_CLASS_BK && v.saved[0]->Inventory[0].serial == 0);
    assert(ArenaCards::sealed.empty() && bag[13].m_Index == -1);
    p.DBClass = v.saved[2]->Class;
    p.Class = p.DBClass / 16;
    p.ChangeUp = RoleCard::Advancement(p.DBClass);
    for (int slot=0; slot<2; ++slot) {
        auto item = makeItem(v.saved[2]->Inventory[slot].index);
        item.m_Serial = v.saved[2]->Inventory[slot].serial;
        assert(gItemManager.InventoryAddItem(p.Index, item, slot) == slot);
    }
    assert(bag[0].m_TwoHand && bag[0].m_Serial == 781 && bag[1].m_Serial == 782);
    Release(p.Index);
    std::puts("Paladin OK: E6, spawn layouts, purchase, slot isolation, reconnect, card round trip, real item catalog and hand matrix.");
}
