// MercenaryEquipPolicyTest.cpp -- task-170 (MERC-EQUIP) offline tests.
// Pure policy tests for the player-bag <-> mercenary equipment rules shared by
// the MapServer and the client.  Build (x64 portable cl):
//   cl /nologo /EHsc /O2 /W3 MercenaryEquipPolicyTest.cpp
// Run: MercenaryEquipPolicyTest.exe   (exit code 0 = all PASS)
#include "../Library/Shared/MercenaryEquipPolicy.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace MercenaryEquipPolicy;

static int g_pass = 0;
static int g_fail = 0;

static void check(bool ok, const char *id, const char *what)
{
    if (ok) { ++g_pass; printf("PASS %s %s\n", id, what); }
    else { ++g_fail; printf("FAIL %s %s\n", id, what); }
}

static void fillEmpty(bool occ[3][3][8], bool value)
{
    for (int a = 0; a < 3; ++a)
        for (int b = 0; b < 3; ++b)
            for (int c = 0; c < 8; ++c) occ[a][b][c] = value;
}

int main()
{
    // ---- frozen slot order / wire numbering --------------------------------
    check(Weapon == 0 && Offhand == 1 && Head == 2 && Armor == 3 &&
          Neck == 4 && Shoes == 5 && Accessory1 == 6 && Accessory2 == 7 &&
          SlotCount == 8, "E01", "slot order eq1..eq8 frozen (weapon/offhand/head/armor/neck/shoes/acc1/acc2)");
    check(ValidSlot(0) && ValidSlot(7) && !ValidSlot(-1) && !ValidSlot(8), "E02", "ValidSlot 0..7 only");
    check(ValidWireSlot(1) && ValidWireSlot(8) && !ValidWireSlot(0) && !ValidWireSlot(9), "E03", "wire slot 1..8 only");
    check(WireToIndex(1) == Weapon && WireToIndex(8) == Accessory2 && WireToIndex(7) == Accessory1, "E04", "wire slot N maps to eqN = index N-1");

    // ---- wear_able -> slot (same mapping as OP_Inv.cpp equip_able / CItem.h) --
    check(SlotForWear(2) == Weapon, "E05", "wear 2 (right hand) -> eq1 weapon");
    check(SlotForWear(10) == Weapon, "E06", "wear 10 (two-hand) -> eq1 weapon");
    check(SlotForWear(3) == Offhand, "E07", "wear 3 (left hand/shield) -> eq2 offhand");
    check(SlotForWear(4) == Head, "E08", "wear 4 (head) -> eq3");
    check(SlotForWear(5) == Armor, "E09", "wear 5 (body) -> eq4 armor");
    check(SlotForWear(6) == Neck, "E10", "wear 6 (neck) -> eq5 necklace");
    check(SlotForWear(7) == Shoes, "E11", "wear 7 (shoes) -> eq6");
    check(SlotForWear(8) == Accessory1, "E12", "wear 8 (unique/accessory) -> eq7 base, eq8 allowed");
    check(SlotForWear(0) == -1 && SlotForWear(1) == -1 && SlotForWear(9) == -1 &&
          SlotForWear(11) == -1 && SlotForWear(-1) == -1, "E13", "non-wear values rejected");
    check(IsAccessoryWear(8) && !IsAccessoryWear(2) && !IsAccessoryWear(10) && !IsAccessoryWear(7), "E14", "IsAccessoryWear only 8");

    // ---- item type allow-list (6 weapon, 8 armor, 9 accessory, 10 ETC) ------
    check(IsTransferableItemType(6) && IsTransferableItemType(8) &&
          IsTransferableItemType(9) && IsTransferableItemType(10), "E15", "types 6/8/9/10 transferable");
    check(!IsTransferableItemType(7) && !IsTransferableItemType(5) && !IsTransferableItemType(11) &&
          !IsTransferableItemType(13) && !IsTransferableItemType(0) && !IsTransferableItemType(-1), "E16", "disposable 7 / tool 5 / object 13 rejected");

    // ---- target slot resolution --------------------------------------------
    int out = -99;
    check(ResolveTargetSlot(Weapon, -1, false, false, out) && out == Weapon, "E17", "auto: weapon -> eq1");
    check(ResolveTargetSlot(Offhand, -1, false, false, out) && out == Offhand, "E18", "auto: offhand -> eq2");
    check(ResolveTargetSlot(Head, -1, false, false, out) && out == Head, "E19", "auto: head -> eq3");
    check(ResolveTargetSlot(Armor, -1, false, false, out) && out == Armor, "E20", "auto: armor -> eq4");
    check(ResolveTargetSlot(Neck, -1, false, false, out) && out == Neck, "E21", "auto: necklace -> eq5");
    check(ResolveTargetSlot(Shoes, -1, false, false, out) && out == Shoes, "E22", "auto: shoes -> eq6");
    check(ResolveTargetSlot(Accessory1, -1, false, false, out) && out == Accessory1, "E23", "auto: accessory, both empty -> eq7 first");
    check(ResolveTargetSlot(Accessory1, -1, true, false, out) && out == Accessory2, "E24", "auto: eq7 occupied, eq8 empty -> eq8");
    check(ResolveTargetSlot(Accessory1, -1, false, true, out) && out == Accessory1, "E25", "auto: eq7 empty, eq8 occupied -> eq7");
    check(ResolveTargetSlot(Accessory1, -1, true, true, out) && out == Accessory1, "E26", "auto: both occupied -> replace eq7 (old returns to source bag cell)");
    check(ResolveTargetSlot(Accessory1, Accessory2, true, false, out) && out == Accessory2, "E27", "explicit: accessory -> eq8");
    check(ResolveTargetSlot(Accessory1, Accessory1, true, false, out) && out == Accessory1, "E28", "explicit: accessory -> eq7 (replace)");
    check(!ResolveTargetSlot(Accessory1, Weapon, false, false, out) && out == -1, "E29", "explicit: accessory -> weapon slot rejected");
    check(!ResolveTargetSlot(Accessory1, 8, false, false, out) && out == -1, "E30", "explicit: slot index 8 out of range rejected");
    check(ResolveTargetSlot(Head, Head, true, true, out) && out == Head, "E31", "explicit: matching non-accessory slot accepted");
    check(!ResolveTargetSlot(Head, Shoes, false, false, out) && out == -1, "E32", "explicit: type mismatch rejected");
    check(!ResolveTargetSlot(Weapon, 2, false, false, out) && out == -1, "E33", "explicit: boots item cannot go to weapon slot");
    check(!ResolveTargetSlot(-1, -1, false, false, out) && out == -1, "E34", "invalid wearSlot rejected");
    check(!ResolveTargetSlot(Head, -2, false, false, out) && out == -1, "E35", "out-of-range negative request rejected");

    // ---- 72-cell bag (3 pages x 3 rows x 8 cols) ----------------------------
    check(ValidBagCell(0, 0, 0) && ValidBagCell(2, 2, 7) && ValidBagCell(1, 1, 3), "E36", "bag cell valid corners");
    check(!ValidBagCell(-1, 0, 0) && !ValidBagCell(3, 0, 0) && !ValidBagCell(0, 3, 0) &&
          !ValidBagCell(0, 0, 8) && !ValidBagCell(0, -1, 0), "E37", "bag cell out-of-range rejected");

    bool occ[3][3][8];
    int p = -9, r = -9, c = -9;
    fillEmpty(occ, false);
    FindEmptyBagCell(occ, 1, p, r, c);
    check(p == 1 && r == 0 && c == 0, "E38", "all empty + prefer page 1 -> 1,0,0");
    FindEmptyBagCell(occ, -5, p, r, c);
    check(p == 0 && r == 0 && c == 0, "E39", "invalid prefer page falls back to page 0");
    FindEmptyBagCell(occ, 99, p, r, c);
    check(p == 0 && r == 0 && c == 0, "E40", "prefer page 99 falls back to page 0");

    fillEmpty(occ, false);
    for (int b = 0; b < 3; ++b) for (int d = 0; d < 8; ++d) occ[0][b][d] = true;
    FindEmptyBagCell(occ, 0, p, r, c);
    check(p == 1 && r == 0 && c == 0, "E41", "current page 0 full -> first cell of page 1 (24/24 -> other page)");
    for (int b = 0; b < 3; ++b) for (int d = 0; d < 8; ++d) occ[1][b][d] = true;
    FindEmptyBagCell(occ, 0, p, r, c);
    check(p == 2 && r == 0 && c == 0, "E42", "pages 0+1 full -> page 2");
    FindEmptyBagCell(occ, 2, p, r, c);
    check(p == 2 && r == 0 && c == 0, "E43", "prefer page 2 when it has room");
    for (int b = 0; b < 3; ++b) for (int d = 0; d < 8; ++d) occ[2][b][d] = true;
    occ[2][2][7] = false;
    FindEmptyBagCell(occ, 2, p, r, c);
    check(p == 2 && r == 2 && c == 7, "E44", "last free cell 2,2,7 found");
    occ[2][2][7] = true;
    FindEmptyBagCell(occ, 0, p, r, c);
    check(p == -1 && r == -1 && c == -1, "E45", "72/72 full -> no cell (-1)");

    fillEmpty(occ, false);
    for (int b = 0; b < 3; ++b) for (int d = 0; d < 8; ++d) occ[0][b][d] = true;
    occ[0][1][3] = false; // page 0 full except one cell (0,1,3)
    FindEmptyBagCell(occ, 0, p, r, c);
    check(p == 0 && r == 1 && c == 3, "E46", "first empty found in page/row/col scanning order (skips occupied cells)");

    // ---- damage decoding (total*10000 + random) -----------------------------
    Damage d = DecodeDamage(0);
    check(d.total == 0 && d.random == 0, "E47", "damage 0 -> 0/0");
    d = DecodeDamage(-50);
    check(d.total == 0 && d.random == 0, "E48", "negative stored damage -> 0/0");
    d = DecodeDamage(123);
    check(d.total == 0 && d.random == 123, "E49", "damage 123 -> total 0 random 123");
    d = DecodeDamage(10000);
    check(d.total == 1 && d.random == 0, "E50", "damage 10000 -> total 1 random 0");
    d = DecodeDamage(12345);
    check(d.total == 1 && d.random == 2345, "E51", "damage 12345 -> total 1 random 2345");
    d = DecodeDamage(99999999);
    check(d.total == 9999 && d.random == 9999, "E52", "damage 99999999 -> total 9999 random 9999");
    d = DecodeDamage(100020000);
    check(d.total == -2 && d.random == 0, "E53", "over 1e8: negative total -2, random 0");
    d = DecodeDamage(100000123);
    check(d.total == 0 && d.random == -123, "E54", "over 1e8 remainder -> negative random -123");

    // ---- HP cap change (SyncEntityStats rule) --------------------------------
    check(ApplyHpCap(100, 100, 150) == 150, "E55", "cap up 100->150 at full HP -> 150 (heals by delta)");
    check(ApplyHpCap(150, 150, 120) == 120, "E56", "cap down 150->120 at full HP -> 120");
    check(ApplyHpCap(80, 100, 150) == 130, "E57", "damaged (80/100), cap up +50 -> 130/150 (damage preserved)");
    check(ApplyHpCap(80, 100, 60) == 40, "E58", "damaged (80/100, 20 damage), cap down to 60 -> 40/60 (damage preserved)");
    check(ApplyHpCap(1, 100, 50) == 1, "E59", "cap down never kills: 1 HP stays 1");
    check(ApplyHpCap(0, 100, 50) == 1, "E60", "even 0 HP clamps to 1 (alive merc never dies from equip)");
    check(ApplyHpCap(200, 100, 150) == 150, "E61", "over-cap cur HP clamps to new cap");
    check(ApplyHpCap(50, 50, 50) == 50, "E62", "cap unchanged keeps HP");

    // ---- wire token parsers (shared by player protocol + /merc chat + admin) --
    int bp = -9, br = -9, bc = -9;
    check(ParseBagToken("bag=0,1,2", bp, br, bc) && bp == 0 && br == 1 && bc == 2, "E63", "parse bag=0,1,2");
    check(ParseBagToken("slot=3 bag=2,2,7", bp, br, bc) && bp == 2 && br == 2 && bc == 7, "E64", "parse bag token among other tokens");
    check(ParseBagToken("page=2 bag=1,0,4", bp, br, bc) && bp == 1 && br == 0 && bc == 4, "E65", "parse bag before/after page");
    check(!ParseBagToken("slot=3 page=1", bp, br, bc) && bp == -1 && br == -1 && bc == -1, "E66", "missing bag token -> false, -1s");
    check(!ParseBagToken("bag=0,1", bp, br, bc), "E67", "malformed bag=0,1 rejected");
    check(!ParseBagToken("bag=a,b,c", bp, br, bc), "E68", "non-numeric bag rejected");
    check(ParseBagToken("bag=-1,0,0", bp, br, bc) && bp == -1 && br == 0 && bc == 0, "E69", "parser leaves range validation to caller");
    check(!ParseBagToken("", bp, br, bc), "E70", "empty rest -> false");

    check(ParseKeyInt("slot=3", "slot", -1) == 3, "E71", "parse slot=3");
    check(ParseKeyInt("slot=8", "slot", -1) == 8, "E72", "parse slot=8");
    check(ParseKeyInt("bag=1,2,3 slot=7 page=2", "slot", -1) == 7, "E73", "parse slot among tokens");
    check(ParseKeyInt("bag=1,2,3 slot=7 page=2", "page", -1) == 2, "E74", "parse page among tokens");
    check(ParseKeyInt("bag=1,2,3", "slot", -1) == -1, "E75", "absent key -> default");
    check(ParseKeyInt("slot=0", "slot", -1) == 0, "E76", "slot=0 parsed (caller rejects 0 as out of 1..8)");
    check(ParseKeyInt("slot=9", "slot", -1) == 9, "E77", "slot=9 parsed (caller rejects)");
    check(ParseKeyInt("slot=abc", "slot", -5) == 0, "E78", "atoi semantics: slot=abc -> 0 (rejected later as wrong type / out of range)");
    check(ParseKeyInt("page=1", "slot", -1) == -1, "E79", "key prefix does not match other keys");

    // ---- client-helper wire strings round-trip through the server parsers ----
    {
        // EQUIP bag=0,1,2 slot=7  (client GmDevMercEquipToSlot; server receives rest)
        const std::string rest = "bag=0,1,2 slot=7";
        int q1, q2, q3;
        const bool hasBag = ParseBagToken(rest, q1, q2, q3);
        const int wireSlot = ParseKeyInt(rest, "slot", -1);
        check(hasBag && ValidBagCell(q1, q2, q3) && ValidWireSlot(wireSlot) &&
              WireToIndex(wireSlot) == Accessory1 &&
              ResolveTargetSlot(Accessory1, WireToIndex(wireSlot), true, false, out) && out == Accessory1,
              "E80", "client EQUIP explicit-slot string parses and resolves to eq7");
        check(!ResolveTargetSlot(Accessory1, q1, true, false, out),
              "E81", "sanity: passing bag page (0) as an explicit slot is rejected");
    }
    {
        // EQUIP bag=2,2,7 (Shift+Right-click, no slot) -> auto placement.
        const std::string rest = "bag=2,2,7";
        int q1, q2, q3;
        const bool hasBag = ParseBagToken(rest, q1, q2, q3);
        const int wireSlot = ParseKeyInt(rest, "slot", -1);
        check(hasBag && ValidBagCell(q1, q2, q3) && wireSlot == -1 &&
              ResolveTargetSlot(Accessory1, wireSlot, false, true, out) && out == Accessory1,
              "E82", "client EQUIP auto string -> eq7 when eq7 empty, eq8 occupied");
        check(hasBag && q1 == 2 && q2 == 2 && q3 == 7, "E83", "bag=2,2,7 keeps 3rd page / last row/col");
    }
    {
        // UNEQUIP slot=8 bag=2,2,7 (explicit destination) -> target must be empty.
        const std::string rest = "slot=8 bag=2,2,7";
        int q1, q2, q3;
        const bool hasBag = ParseBagToken(rest, q1, q2, q3);
        const int wireSlot = ParseKeyInt(rest, "slot", -1);
        check(hasBag && ValidBagCell(q1, q2, q3) && wireSlot == 8 && WireToIndex(wireSlot) == Accessory2,
              "E84", "client UNEQUIP explicit bag string parses (slot 8 -> eq8; bag 2,2,7)");
    }
    {
        // UNEQUIP slot=3 page=1 (auto destination with preferred page).
        const std::string rest = "slot=3 page=1";
        int q1, q2, q3;
        const bool hasBag = ParseBagToken(rest, q1, q2, q3);
        const int wireSlot = ParseKeyInt(rest, "slot", -1);
        const int page = ParseKeyInt(rest, "page", -1);
        check(!hasBag && wireSlot == 3 && WireToIndex(wireSlot) == Head && page == 1,
              "E85", "client UNEQUIP auto string -> slot 3 = eq3 head, preferred page 1");
    }
    {
        // /merc chat form: "equip bag=0,0,0 slot=4" and admin "EQUIP owner bag=... slot=...".
        const std::string rest = "bag=0,0,0 slot=4";
        int q1, q2, q3;
        check(ParseBagToken(rest, q1, q2, q3) && q1 == 0 && q2 == 0 && q3 == 0 &&
              ParseKeyInt(rest, "slot", -1) == 4 && WireToIndex(4) == Armor,
              "E86", "chat/admin token form bag=0,0,0 slot=4 -> eq4 armor");
    }

    printf("\nMercenaryEquipPolicyTest: %d passed, %d failed\n", g_pass, g_fail);
    if (g_fail > 0) { printf("RESULT: FAIL\n"); return 1; }
    printf("RESULT: PASS\n");
    return 0;
}
