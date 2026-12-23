#ifndef DRAGON_WIDE_AREA_POLICY_H
#define DRAGON_WIDE_AREA_POLICY_H

// Server-wide AOI and gameplay-range policy for native widescreen clients.
//
// client-win32 B2 worst camera-origin envelopes relative to the actor anchor:
//   1280x720 : X +/-964, above 356, below 372 pixels
//   1920x1080: X +/-1444, above 516, below 572 pixels
//
// Visibility intentionally freezes at the 1080p worst case.  In addition to
// that envelope we allow 160 pixels (five tiles) for sprite/animation/effect
// outlines and camera catch-up before rounding outward to whole 32px tiles.
// REMOVE adds four more tiles of hysteresis, so it is strictly wider than ADD.
//
// Combat-shot callbacks have their own authoritative envelope, not derived
// from REMOVE: 256 pixels (eight tiles) beyond the 1080p camera envelope for
// target drift during flight, aiming outlines, and camera catch-up, rounded
// outward to whole tiles.  It sits between ADD and REMOVE: every target newly
// replicated by ADD is hittable, as are targets still inside REMOVE hysteresis.
namespace DragonWideArea
{
constexpr int TileSize = 32;

constexpr int WorstCameraHalfX = 1444;
constexpr int WorstCameraAbove = 516;
constexpr int WorstCameraBelow = 572;
constexpr int WorstCameraHalfY = 572; // symmetric server-side bound

constexpr int AoiVisibilityGuardPx = 160;
constexpr int AoiRemoveHysteresisPx = 128;

// ceil((1444 + 160) / 32) * 32 = 51 * 32 = 1632
constexpr int AoiAddHalfX = 51 * TileSize;
// ceil((572 + 160) / 32) * 32 = 23 * 32 = 736
constexpr int AoiAddHalfY = 23 * TileSize;
constexpr int AoiRemoveHalfX = AoiAddHalfX + AoiRemoveHysteresisPx; // 1760
constexpr int AoiRemoveHalfY = AoiAddHalfY + AoiRemoveHysteresisPx; // 864

constexpr int ShotTargetGuardPx = 256;
// ceil((1444 + 256) / 32) * 32 = 54 * 32 = 1728
constexpr int ShotTargetHalfX = 54 * TileSize;
// ceil((572 + 256) / 32) * 32 = 26 * 32 = 832
constexpr int ShotTargetHalfY = 26 * TileSize;

// Per-connection and per-CHARLIST area tables used to be 1000 entries.  The
// 1080p rectangle is several times larger, so 8192 keeps more than one live
// slot per 32px tile position in the ADD rectangle while remaining a bounded
// fixed allocation.  Area.cpp logs every failed add instead of dropping it
// silently; callers must not report a successful relationship on failure.
constexpr int AreaTableCapacity = 8192;

// The original 800x520 "area reward" eligibility was exactly the old ADD
// rectangle in pixels.  Freeze that server rule rather than letting the larger
// display quietly pay more players.
constexpr int LegacyRewardHalfX = 18 * TileSize; // 576
constexpr int LegacyRewardHalfY = 14 * TileSize; // 448

// Legacy addEXP used BoxAndDotCrash(MoveSx-15, MoveSy-15, 30, 30, ...), whose
// inclusive implementation is abs(delta tile) <= 15 on both axes.  Preserve
// that historical intent, independent from whether both players are in AOI.
constexpr int PartyExpHalfTiles = 15;

inline bool WithinShotTargetEnvelope(long long dx, long long dy)
{
    return dx >= -static_cast<long long>(ShotTargetHalfX) &&
        dx <= static_cast<long long>(ShotTargetHalfX) &&
        dy >= -static_cast<long long>(ShotTargetHalfY) &&
        dy <= static_cast<long long>(ShotTargetHalfY);
}

inline bool WithinLegacyRewardRange(int npcX, int npcY, int playerX, int playerY)
{
    const long long dx = static_cast<long long>(playerX) - npcX;
    const long long dy = static_cast<long long>(playerY) - npcY;
    return dx >= -static_cast<long long>(LegacyRewardHalfX) &&
        dx <= static_cast<long long>(LegacyRewardHalfX) &&
        dy >= -static_cast<long long>(LegacyRewardHalfY) &&
        dy <= static_cast<long long>(LegacyRewardHalfY);
}

inline bool WithinPartyExpShareRange(int actorTileX, int actorTileY,
    int otherTileX, int otherTileY)
{
    const long long dx = static_cast<long long>(otherTileX) - actorTileX;
    const long long dy = static_cast<long long>(otherTileY) - actorTileY;
    return dx >= -static_cast<long long>(PartyExpHalfTiles) &&
        dx <= static_cast<long long>(PartyExpHalfTiles) &&
        dy >= -static_cast<long long>(PartyExpHalfTiles) &&
        dy <= static_cast<long long>(PartyExpHalfTiles);
}

template <typename Entry>
inline int FindFirstFreeAreaSlot(const Entry* table, int capacity, int highWater)
{
    if (!table || capacity <= 0) return -1;
    if (highWater < 0) highWater = 0;
    if (highWater > capacity) highWater = capacity;
    for (int i = 0; i < highWater; ++i)
        if (table[i].bAlive == 0) return i;
    return highWater < capacity ? highWater : -1;
}

template <typename Entry>
inline int FindFirstFreeAreaSlot(const Entry* table, int capacity)
{
    return FindFirstFreeAreaSlot(table, capacity, capacity);
}

// Area tables keep a per-owner high-water mark instead of scanning all 8192
// slots.  All slot creation/removal must go through these helpers so the mark
// can never drop below a live entry.
template <typename Entry>
inline int FindAreaEntryIndex(const Entry* table, int highWater, int type, int id)
{
    if (!table) return -1;
    for (int i = 0; i < highWater; ++i)
        if (table[i].bAlive != 0 && table[i].Type == type && table[i].ID == id)
            return i;
    return -1;
}

template <typename Entry>
inline void MarkAreaSlotAlive(const Entry* table, int& highWater, int slot)
{
    (void)table;
    if (slot >= highWater) highWater = slot + 1;
}

template <typename Entry>
inline void ClearAreaSlot(Entry* table, int& highWater, int slot)
{
    if (!table || slot < 0 || slot >= highWater) return;
    table[slot].bAlive = 0;
    while (highWater > 0 && table[highWater - 1].bAlive == 0) --highWater;
}
}

#endif
