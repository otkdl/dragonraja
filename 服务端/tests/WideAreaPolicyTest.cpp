#include "../Mapserver/HigherLayers/WideAreaPolicy.h"
#include <cassert>
#include <cstdio>

using namespace DragonWideArea;

// Visibility is frozen at the 1080p B2 worst-case camera envelope plus guard,
// rounded outward to whole server tiles.  1280x720 and 1920x1080 both fit.
static_assert(AoiAddHalfX >= 1444 + AoiVisibilityGuardPx, "X guard missing");
static_assert(AoiAddHalfY >= 572 + AoiVisibilityGuardPx, "Y guard missing");
static_assert(AoiAddHalfY >= 516 + AoiVisibilityGuardPx, "top guard missing");
static_assert(AoiAddHalfX == 1632 && AoiAddHalfY == 736, "documented ADD bounds");
static_assert(AoiRemoveHalfX > AoiAddHalfX && AoiRemoveHalfY > AoiAddHalfY,
    "REMOVE must be strictly wider than ADD");
static_assert(AoiRemoveHalfX == 1760 && AoiRemoveHalfY == 864,
    "documented REMOVE bounds");

// Shot target authority is independent of AOI REMOVE and includes the whole
// ADD rectangle plus target movement/hysteresis slack.
static_assert(ShotTargetHalfX > AoiAddHalfX && ShotTargetHalfX < AoiRemoveHalfX,
    "independent X shot envelope must not alias REMOVE and must include ADD");
static_assert(ShotTargetHalfY > AoiAddHalfY && ShotTargetHalfY < AoiRemoveHalfY,
    "independent Y shot envelope must not alias REMOVE and must include ADD");
static_assert(ShotTargetHalfX >= 1444 + ShotTargetGuardPx, "shot X guard missing");
static_assert(ShotTargetHalfY >= 572 + ShotTargetGuardPx, "shot Y guard missing");
static_assert(ShotTargetHalfX == 1728 && ShotTargetHalfY == 832,
    "documented shot envelope bounds");

// Gameplay ranges are fixed rules, not aliases of the widescreen viewport.
static_assert(LegacyRewardHalfX == 18 * 32 && LegacyRewardHalfY == 14 * 32,
    "legacy reward rectangle must stay frozen");
static_assert(PartyExpHalfTiles == 15,
    "legacy inclusive 30-wide box is delta <= 15 on each axis");
static_assert(AreaTableCapacity == 8192 && AreaTableCapacity > 1000,
    "area capacity must replace the old 1000-entry ceiling");
static_assert(AreaTableCapacity > (2 * AoiAddHalfX / TileSize + 1) *
    (2 * AoiAddHalfY / TileSize + 1),
    "capacity exceeds one live entry per tile position in the ADD rectangle");

struct AreaEntry { int bAlive; };
struct TypedAreaEntry { int bAlive; int Type; int ID; };

static void TestShotEnvelope()
{
    assert(WithinShotTargetEnvelope(0, 0));
    assert(WithinShotTargetEnvelope(ShotTargetHalfX, 0));
    assert(WithinShotTargetEnvelope(-ShotTargetHalfX, 0));
    assert(WithinShotTargetEnvelope(0, ShotTargetHalfY));
    assert(WithinShotTargetEnvelope(0, -ShotTargetHalfY));
    assert(WithinShotTargetEnvelope(ShotTargetHalfX, ShotTargetHalfY));
    assert(!WithinShotTargetEnvelope(ShotTargetHalfX + 1, 0));
    assert(!WithinShotTargetEnvelope(-ShotTargetHalfX - 1, 0));
    assert(!WithinShotTargetEnvelope(0, ShotTargetHalfY + 1));
    assert(!WithinShotTargetEnvelope(0, -ShotTargetHalfY - 1));
    // Target at the old REMOVE boundary is no longer at the authority edge.
    assert(WithinShotTargetEnvelope(21 * 32, 0));
    assert(WithinShotTargetEnvelope(0, 17 * 32));
    // Camera worst cases for both supported layouts.
    assert(WithinShotTargetEnvelope(964, 372) && WithinShotTargetEnvelope(-964, -356));
    assert(WithinShotTargetEnvelope(1444, 572) && WithinShotTargetEnvelope(-1444, -516));
}

static void TestRewardRange()
{
    const int x = 10000, y = 20000;
    assert(WithinLegacyRewardRange(x, y, x + 576, y + 448));
    assert(WithinLegacyRewardRange(x, y, x - 576, y - 448));
    assert(WithinLegacyRewardRange(x, y, x - 576, y + 448));
    assert(WithinLegacyRewardRange(x, y, x + 576, y - 448));
    assert(!WithinLegacyRewardRange(x, y, x + 577, y));
    assert(!WithinLegacyRewardRange(x, y, x - 577, y));
    assert(!WithinLegacyRewardRange(x, y, x, y + 449));
    assert(!WithinLegacyRewardRange(x, y, x, y - 449));
    // Wider AOI examples must not become new reward eligibility at fixed rule.
    assert(!WithinLegacyRewardRange(x, y, x + 964, y + 372));
    assert(!WithinLegacyRewardRange(x, y, x + 1444, y + 572));
}

static void TestPartyExpRange()
{
    assert(WithinPartyExpShareRange(100, 100, 85, 85));
    assert(WithinPartyExpShareRange(100, 100, 115, 115));
    assert(WithinPartyExpShareRange(100, 100, 85, 115));
    assert(WithinPartyExpShareRange(100, 100, 115, 85));
    assert(!WithinPartyExpShareRange(100, 100, 84, 100));
    assert(!WithinPartyExpShareRange(100, 100, 116, 100));
    assert(!WithinPartyExpShareRange(100, 100, 100, 84));
    assert(!WithinPartyExpShareRange(100, 100, 100, 116));
    // Both extremes of the old 800x520 AOI Y=14 tile cutoff are now classified
    // only by the documented legacy +/-15 tile rule.
    assert(WithinPartyExpShareRange(100, 100, 100, 115));
    assert(WithinPartyExpShareRange(100, 100, 100, 85));
}

static void TestAreaCapacity()
{
    AreaEntry table[AreaTableCapacity] = {};
    assert(FindFirstFreeAreaSlot(table, AreaTableCapacity) == 0);
    for (int i = 0; i < AreaTableCapacity; ++i) table[i].bAlive = 1;
    assert(FindFirstFreeAreaSlot(table, AreaTableCapacity) == -1);
    table[AreaTableCapacity - 1].bAlive = 0;
    assert(FindFirstFreeAreaSlot(table, AreaTableCapacity) == AreaTableCapacity - 1);
    table[0].bAlive = 0;
    assert(FindFirstFreeAreaSlot(table, AreaTableCapacity) == 0);
    assert(FindFirstFreeAreaSlot(table, 0) == -1);
    assert(FindFirstFreeAreaSlot(static_cast<const AreaEntry*>(nullptr), 4) == -1);
}

static void TestAreaHighWater()
{
    TypedAreaEntry table[8] = {};
    int high = 0;
    assert(FindFirstFreeAreaSlot(table, 8, high) == 0);
    table[0].bAlive = 1; MarkAreaSlotAlive(table, high, 0);
    assert(high == 1);
    table[1].bAlive = 1; MarkAreaSlotAlive(table, high, 1);
    assert(high == 2);
    assert(FindFirstFreeAreaSlot(table, 8, high) == 2);
    table[2].bAlive = 1; MarkAreaSlotAlive(table, high, 2);
    assert(high == 3);
    // Only the active prefix is scanned: the eighth slot is untouched here.
    assert(FindFirstFreeAreaSlot(table, 8, high) == 3);
    table[1].Type = 7; table[1].ID = 42;
    assert(FindAreaEntryIndex(table, high, 7, 42) == 1);
    assert(FindAreaEntryIndex(table, high, 7, 43) == -1);
    ClearAreaSlot(table, high, 1);
    assert(high == 3 && table[1].bAlive == 0);
    assert(FindFirstFreeAreaSlot(table, 8, high) == 1);
    ClearAreaSlot(table, high, 2);
    assert(high == 1 && table[2].bAlive == 0);
    ClearAreaSlot(table, high, 0);
    assert(high == 0 && table[0].bAlive == 0);
    assert(FindFirstFreeAreaSlot(table, 8, high) == 0);
    // Filling the bounded prefix never scans or writes past capacity.
    for (int i = 0; i < 8; ++i) { table[i].bAlive = 1; MarkAreaSlotAlive(table, high, i); }
    assert(high == 8 && FindFirstFreeAreaSlot(table, 8, high) == -1);
    ClearAreaSlot(table, high, 7);
    assert(high == 7 && FindFirstFreeAreaSlot(table, 8, high) == 7);
    ClearAreaSlot(table, high, 100); // out-of-range clears are ignored
    assert(high == 7);
}

int main()
{
    TestShotEnvelope();
    TestRewardRange();
    TestPartyExpRange();
    TestAreaCapacity();
    TestAreaHighWater();
    std::puts("Wide-area bounds, gameplay ranges, and capacity boundary passed");
    return 0;
}
