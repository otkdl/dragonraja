#pragma once
// MercenaryEquipPolicy.h -- task-170 (MERC-EQUIP).
//
// Pure, shared rules for the player-bag <-> mercenary equipment transfer.
// Used by the MapServer (MercenaryManager.cpp), the client (GmDevMerc.cpp)
// and the offline tests (tests/MercenaryEquipPolicyTest.cpp).
//
// Slot order (data index == eqN - 1) is FROZEN and shared by the client
// kEqNames, DB mercenary.eq1..eq8, DETAIL.eq and MERC-UI-REF-LAYOUT section 4.2:
//   0 eq1 weapon       1 eq2 offhand      2 eq3 head        3 eq4 armor
//   4 eq5 necklace     5 eq6 shoes        6 eq7 accessory1  7 eq8 accessory2
//
// Legal target derives from the item's existing wear_able field, the same rule
// the native player-equip path uses (OP_Inv.cpp equip_able):
//   2/10 -> weapon(eq1), 3 -> offhand(eq2), 4 -> head(eq3), 5 -> armor(eq4),
//   6 -> necklace(eq5), 7 -> shoes(eq6), 8 -> accessory(eq7|eq8).
// Item types follow CItem.h: 6 weapon, 8 armor, 9 accessory, 10 ETC; type 7
// (disposable/stackable) is rejected because eqN is an item id only.
//
// Server-side class/level/flags checks (CItem::GetClass*WearAble,
// GetNeed3Lv, IA2_* immovable flags) stay in MercenaryManager.cpp; this header
// only holds the deterministic rules that are worth unit-testing and that both
// client and server must agree on.
#include <string>
#include <sstream>
#include <cstdio>
#include <cstdlib>

namespace MercenaryEquipPolicy
{
enum Slot
{
    Weapon = 0,
    Offhand = 1,
    Head = 2,
    Armor = 3,
    Neck = 4,
    Shoes = 5,
    Accessory1 = 6,
    Accessory2 = 7,
    SlotCount = 8
};

inline bool ValidSlot(int slot) { return slot >= 0 && slot < SlotCount; }
// Wire form is 1-based: 1 = eq1 ... 8 = eq8 (see EQUIP/UNEQUIP/UI-REF-LAYOUT).
inline bool ValidWireSlot(int slot1) { return slot1 >= 1 && slot1 <= 8; }
inline int WireToIndex(int slot1) { return slot1 - 1; }

inline int SlotForWear(int wear)
{
    switch (wear)
    {
    case 2: case 10: return Weapon;
    case 3: return Offhand;
    case 4: return Head;
    case 5: return Armor;
    case 6: return Neck;
    case 7: return Shoes;
    case 8: return Accessory1;
    default: return -1;
    }
}

inline bool IsAccessoryWear(int wear) { return wear == 8; }

inline bool IsTransferableItemType(int type)
{
    return type == 6 || type == 8 || type == 9 || type == 10;
}

// Choose the destination slot for a validated item.
//   wearSlot      canonical slot from SlotForWear(wear), -1 if not wearable.
//   reqSlot       explicit 0-based target index (wire slot 1..8 converted via
//                 WireToIndex by the caller), or -1 for auto.
//   eq7Occupied / eq8Occupied  current mercenary slot state.
// Auto rule: accessories take the first empty accessory slot, and replace
// Accessory1 (eq7) when both are occupied (the old item is swapped back into
// the source bag cell, so even a 72/72 full bag can replace).  Explicit slot
// requests must be type-compatible: accessories accept eq7 or eq8 only.
inline bool ResolveTargetSlot(int wearSlot, int reqSlot, bool eq7Occupied, bool eq8Occupied, int &outSlot)
{
    outSlot = -1;
    if (!ValidSlot(wearSlot)) return false;
    if (reqSlot < -1) return false;
    if (reqSlot == -1)
    {
        if (wearSlot == Accessory1)
        {
            if (!eq7Occupied) outSlot = Accessory1;
            else if (!eq8Occupied) outSlot = Accessory2;
            else outSlot = Accessory1;
        }
        else
        {
            outSlot = wearSlot;
        }
        return true;
    }
    if (!ValidSlot(reqSlot)) return false;
    if (wearSlot == Accessory1)
    {
        if (reqSlot != Accessory1 && reqSlot != Accessory2) return false;
        outSlot = reqSlot;
        return true;
    }
    if (reqSlot != wearSlot) return false;
    outSlot = wearSlot;
    return true;
}

// Bag = 3 pages x 3 rows x 8 columns = 72 cells (page, row, col).
inline bool ValidBagCell(int page, int row, int col)
{
    return page >= 0 && page < 3 && row >= 0 && row < 3 && col >= 0 && col < 8;
}

// First empty cell, starting at preferPage and wrapping to the other pages.
// Returns page/row/col = -1 when all 72 cells are occupied.
inline void FindEmptyBagCell(const bool occupied[3][3][8], int preferPage, int &page, int &row, int &col)
{
    page = row = col = -1;
    if (preferPage < 0 || preferPage > 2) preferPage = 0;
    for (int k = 0; k < 3; ++k)
    {
        const int a = (preferPage + k) % 3;
        for (int b = 0; b < 3; ++b)
        {
            for (int c = 0; c < 8; ++c)
            {
                if (!occupied[a][b][c])
                {
                    page = a; row = b; col = c;
                    return;
                }
            }
        }
    }
}

// Player item damage encoding: total * 10000 + random; values over 100000000
// are negative-damage items (see EquipItemCalcAttackPower in OP_Inv.cpp).
struct Damage { int total; int random; };
inline Damage DecodeDamage(int dmg)
{
    Damage d;
    d.total = 0;
    d.random = 0;
    if (dmg > 100000000)
    {
        dmg %= 100000000;
        d.total = -(dmg / 10000);
        d.random = -(dmg % 10000);
    }
    else if (dmg > 0)
    {
        d.total = dmg / 10000;
        d.random = dmg % 10000;
    }
    return d;
}

// HP cap change (same rule as SyncEntityStats): keep the accumulated damage,
// i.e. HP += newMax - oldMax, clamped to [1, newMax].  Never kills.
inline int ApplyHpCap(int curHp, int oldMax, int newMax)
{
    int hp = curHp + (newMax - oldMax);
    if (hp < 1) hp = 1;
    if (hp > newMax) hp = newMax;
    return hp;
}

// ---- wire token parsers (shared by player protocol, /merc chat and admin) ----
//   bag=<page>,<row>,<col>
inline bool ParseBagToken(const std::string &rest, int &page, int &row, int &col)
{
    page = row = col = -1;
    std::istringstream rs(rest);
    std::string tok;
    while (rs >> tok)
    {
        if (tok.compare(0, 4, "bag=") != 0) continue;
        int a = -1, b = -1, c = -1;
        if (sscanf(tok.c_str() + 4, "%d,%d,%d", &a, &b, &c) == 3)
        {
            page = a; row = b; col = c;
            return true;
        }
    }
    return false;
}

//   <key>=<integer>  (e.g. slot=1..8, page=0..2); returns defVal if absent.
inline int ParseKeyInt(const std::string &rest, const char *key, int defVal)
{
    if (!key || !key[0]) return defVal;
    const std::string k = std::string(key) + "=";
    std::istringstream rs(rest);
    std::string tok;
    while (rs >> tok)
        if (tok.compare(0, k.size(), k) == 0) return atoi(tok.c_str() + k.size());
    return defVal;
}
} // namespace MercenaryEquipPolicy
