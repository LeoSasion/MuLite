// Client regressions without a graphics context or a running GameServer.
#include "stdafx.h"
#include "game/frame/RenderDerivedState.h"
#include "game/frame/RenderFxSnapshots.h"
#include "game/terrain/TowerGrid.h"
#include "net/PacketInbox.h"
#include "ui/inventory/InventoryPoseTable.h"
#include <cassert>
#include <cstdio>

int SceneFlag = 5;
DWORD EnableMainRender = 1, LoadingWorld = 0;
std::uintptr_t Models = 0;
OBJECT Effects[kEffectPoolSize]{}, Boids[TowerBatCount]{}, Butterfles[10]{}, Planes[100]{};
JOINT Joints[kJointPoolSize]{};
PARTICLE Particles[kParticlePoolSize]{};
char g_RenderPool_07c608a8[100 * 0x2f0]{};

static int saved, animated;
void RenderDerivedState_Cancel() {}
void RenderDerivedState_Forget(const void*) {}
void RenderDerivedState_SaveFx(void* slot, std::size_t bytes, bool object)
{
    assert(slot && bytes);
    ++saved;
    if (object) {
        assert(bytes == sizeof(OBJECT));
        ++animated;
    }
}

static void CheckSnapshots()
{
    Tower::ready = true;
    RenderFxSnapshots_SaveRenderState();
    assert(saved == 0);
    auto& effect = Effects[kEffectPoolSize - 1];
    effect.Live = Boids[0].Live = Joints[0].Live = 1;
    RenderFxSnapshots_SaveRenderState();
    assert(saved == 3 && animated == 2);
    RenderFxView view;
    RenderFxSnapshots_BeginStep();
    RenderFxSnapshots_EndStep();
    assert(RenderFxSnapshots_Owner(&effect, view) && !view.continuous);
    RenderFxSnapshots_BeginStep();
    effect.Type = 1;
    RenderFxSnapshots_EndStep();
    assert(RenderFxSnapshots_Owner(&effect, view) && !view.continuous);
    RenderFxSnapshots_BeginStep();
    effect.Position[0] = 2;
    RenderFxSnapshots_EndStep();
    assert(RenderFxSnapshots_Owner(&effect, view) && view.continuous);
    assert(view.slot == reinterpret_cast<unsigned char*>(&effect));
    assert(view.previous != view.current);
    RenderFxSnapshots_New(&effect);
    assert(RenderFxSnapshots_Owner(&effect, view) && !view.continuous);
    RenderFxSnapshots_BeginStep();
    RenderFxSnapshots_Reset();
    RenderFxSnapshots_EndStep();
    assert(RenderFxSnapshots_Owner(&Boids[0], view) && !view.continuous);
    assert(view.previous == view.current);
}

// C4 carries a serial number before the F3:10 inventory message. The
// normalized packet is 613 bytes even though its C1 length byte wraps.
static void CheckInventoryFrame()
{
    PacketInbox inbox;
    PacketInbox::Bytes wire{0xc4, 0, 0, 17, 0xf3, 0x10, 76};
    for (int slot = 0; slot < 76; ++slot) {
        wire.push_back(static_cast<std::uint8_t>(slot));
        wire.insert(wire.end(), 7, 0);
    }
    wire[1] = static_cast<std::uint8_t>(wire.size() >> 8);
    wire[2] = static_cast<std::uint8_t>(wire.size());
    PacketInbox::Bytes pending, packet;
    bool serial = false;
    for (const auto byte : wire) {
        assert(!inbox.Pop(packet, serial));
        pending.push_back(byte);
        assert(inbox.Split(pending));
    }
    assert(pending.empty() && inbox.Pop(packet, serial) && serial);
    assert(packet.size() == 613 && packet[0] == 0xc1 && packet[2] == 0xf3);
    assert(packet[3] == 0x10 && packet[4] == 76 && packet[605] == 75);
    pending = {0xc1, 3, 1, 0xc2, 0, 4, 2, 0xc3, 4, 18, 3, 0xc4, 0};
    assert(inbox.Split(pending) && pending.size() == 2);
    for (int i = 1; i <= 3; ++i) {
        assert(inbox.Pop(packet, serial) && serial == (i == 3));
        assert(packet.back() == i);
    }
    pending.push_back(2);
    assert(!inbox.Split(pending));
}

namespace TowerGrid { Surface floor{}; }

static void CheckTowerGrid()
{
    constexpr int x = TowerGrid::Left;
    constexpr int y = TowerGrid::Height - 1;
    static_assert(TowerGrid::Index(x, 0) == 0);
    static_assert(TowerGrid::Index(255, y) == TowerGrid::Count - 1);

    TowerGrid::floor.wall[0] = 1; // safe zone
    TowerGrid::floor.wall[TowerGrid::Count - 1] = 0x24;
    TowerGrid::Occupy(x, 0);
    TowerGrid::Occupy(255, y);
    assert(TowerGrid::WallAt(x) == 3);
    assert(TowerGrid::WallAt(255 | (y << 8)) == 0x26);
    TowerGrid::ClearOccupants();
    assert(TowerGrid::WallAt(x, 0) == 1);
    assert(TowerGrid::WallAt(255, y) == 0x24);

    // Columns outside the tower must never alias the preceding or next row.
    TowerGrid::Occupy(x - 1, 1);
    TowerGrid::Occupy(256, 0);
    assert(TowerGrid::WallAt(255, 0) == 0 && TowerGrid::WallAt(x, 1) == 0);
    assert(TowerGrid::WallAt(x - 1, 1) == LiteMaps::Blocked);
    assert(TowerGrid::WallAt(256, 0) == LiteMaps::Blocked);
    assert(TowerGrid::WallAt(x, -1) == LiteMaps::Blocked);
    assert(TowerGrid::WallAt(255, y + 1) == LiteMaps::Blocked);
}

int main()
{
    CheckTowerGrid();
    static_assert(InventoryAnchorFor(145, 0).x == 0.50f);
    static_assert(InventoryAnchorFor(259, 0).y == 1.10f);
    static_assert(InventoryAnchorFor(459, 3 << 3).y == 0.50f);
    static_assert(InventoryAnchorFor(469, 1 << 3).x == 0.40f);
    static_assert(InventoryAnchorFor(469, 2 << 3).y == 0.00f);
    CheckInventoryFrame();
    CheckSnapshots();
    std::puts("PASS tower collisions, inventory framing, preview anchors, live FX, slot reuse and reload");
}
