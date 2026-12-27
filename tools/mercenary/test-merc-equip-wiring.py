#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""task-170 (MERC-EQUIP) -- static wiring checks (fast, no build/server needed).

Verifies that the four integration surfaces of the equipment-transfer feature
are actually wired in source (so a refactor cannot silently drop one):
  1. client Shift+Right-click inventory -> EQUIP; merc window/GM panel slot click
  2. shared policy used by both client (slot mask) and server (slot mapping)
  3. player protocol EQUIP/UNEQUIP -> same core as /merc chat + GM admin
  4. DETAIL emits df/atk/wt and the client compact parser consumes them
  5. persistence = one multi-table UPDATE (mercenary.eq1..eq8 + chr_info.inventory)
  6. client helpers for explicit slot / explicit bag destination (merc-hud-left API)

Usage: python tools/mercenary/test-merc-equip-wiring.py   (exit 0 = all PASS)
"""
from __future__ import unicode_literals
import io
import os
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
PASS = 0
FAIL = 0


def read(rel):
    with io.open(os.path.join(ROOT, rel), "r", encoding="utf-8", errors="replace") as f:
        return f.read()


def check(ok, cid, what):
    global PASS, FAIL
    if ok:
        PASS += 1
        print("PASS %s %s" % (cid, what))
    else:
        FAIL += 1
        print("FAIL %s %s" % (cid, what))


def body(src, marker, size=2500):
    i = src.find(marker)
    return src[i:i + size] if i >= 0 else ""


def main():
    mgr = read("服务端/Mapserver/HigherLayers/MercenaryManager.cpp")
    merc = read("服务端/Client/Debug/GmDevMerc.cpp")
    merc_h = read("服务端/Client/Debug/GmDevMerc.h")
    menu = read("服务端/Client/Debug/Menu.cpp")
    pol = read("服务端/Library/Shared/MercenaryEquipPolicy.h")

    # 1. client gesture wiring
    b = body(menu, "void DoRButtonCheckOfMenu", 4000)
    check("case FT_INVENTORY" in b and "VK_SHIFT" in b and "GmDevMercEquipFromBag(first_para, ItemY, ItemX)" in b,
          "W01", "Menu.cpp: FT_INVENTORY Shift+Right-click calls GmDevMercEquipFromBag(page,row,col)")
    check(menu.count("GmDevMercEquipFromBag(first_para, ItemY, ItemX)") == 1, "W02", "single Shift+Right-click wiring call site (no duplicate dispatch)")
    i_shift = menu.find("GmDevMercEquipFromBag(first_para, ItemY, ItemX)")
    i_setpos = menu.find("SetItemPos(INV, first_para, ItemY, ItemX, &pos_s);", i_shift)
    check(0 <= i_shift < i_setpos, "W03", "shift block runs before the legacy right-click use/equip path")
    check('#include "GmDevMerc.h"' in menu, "W04", "Menu.cpp includes GmDevMerc.h")

    # 2. client helpers / API for merc-hud-left
    for fn, cid in [("bool GmDevMercEquipFromBag(int page, int row, int col)", "W05"),
                    ("bool GmDevMercEquipToSlot(int page, int row, int col, int eqSlot1)", "W06"),
                    ("void GmDevMercUnequipSlot(int eqSlot1, int page)", "W07"),
                    ("bool GmDevMercUnequipToBag(int eqSlot1, int page, int row, int col)", "W08")]:
        check(fn + ";" in merc_h and fn in merc, cid, "client API exported + implemented: " + fn.split("(")[0].split()[-1])
    check('"EQUIP bag=%d,%d,%d"' in merc, "W09", "GmDevMercEquipFromBag sends EQUIP bag=p,r,c")
    check('"EQUIP bag=%d,%d,%d slot=%d"' in merc, "W10", "GmDevMercEquipToSlot sends explicit slot=N")
    check('"UNEQUIP slot=%d page=%d"' in merc and '"UNEQUIP slot=%d"' in merc, "W11", "GmDevMercUnequipSlot sends UNEQUIP slot/page")
    check('"UNEQUIP slot=%d bag=%d,%d,%d"' in merc, "W12", "GmDevMercUnequipToBag sends explicit bag destination")

    # 3. client slot click -> UNEQUIP (class window + GM panel)
    # task-171: the compact reference-layout merc window has 8 slots
    # (kMercSlotLocal[8]) instead of the old bottom chips; clicking an occupied
    # slot sends UNEQUIP slot=sl+1 via GmDevMercUnequipSlot, dragging it out to
    # an empty bag cell sends UNEQUIP slot=N bag=p,r,c via GmDevMercUnequipToBag.
    b = body(merc, "bool GmDevMercMouse(", 24000)
    check("MercSlotAt(lx, ly)" in b and "GmDevMercUnequipSlot(sl + 1, CurBagPage())" in b and
          "GmDevMercUnequipToBag(g_dragSlot + 1, sp, sr, sc)" in b and "g_slotPress" in b,
          "W13", "player-facing compact merc window 8-slot click/drag sends UNEQUIP slot=N")
    check("GmPanelEquipSlotHit(lx, ly)" in b and 'MercRun("UNEQUIP", rest.c_str())' in b,
          "W14", "GM panel slot click sends admin UNEQUIP (same core)")

    # 4. shared policy used on both sides
    check('#include "../../Library/Shared/MercenaryEquipPolicy.h"' in mgr and
          '#include "../../Library/Shared/MercenaryEquipPolicy.h"' in merc,
          "W15", "both server and client include MercenaryEquipPolicy.h")
    check("MercenaryEquipPolicy::SlotForWear(wear)" in mgr and "MercenaryEquipPolicy::SlotForWear(GetItemAttr(itemNo, 500))" in merc,
          "W16", "server + client both derive the slot from wear_able via the shared policy")
    check("MercenaryEquipPolicy::ResolveTargetSlot(" in mgr and "MercenaryEquipPolicy::FindEmptyBagCell(" in mgr and
          "MercenaryEquipPolicy::ApplyHpCap(" in mgr and "MercenaryEquipPolicy::DecodeDamage(" in mgr and
          "MercenaryEquipPolicy::IsTransferableItemType(" in mgr,
          "W17", "server uses shared policy for target slot / bag search / HP cap / damage / item type")
    check("inline bool ResolveTargetSlot(" in pol and "inline void FindEmptyBagCell(" in pol and
          "inline int ApplyHpCap(" in pol and "inline bool IsTransferableItemType(" in pol,
          "W18", "policy header defines those pure rules (unit-tested by MercenaryEquipPolicyTest)")

    # 5. server protocol + chat + admin share the same core
    p = body(mgr, "bool MercenaryHandlePlayerProtocol(", 20000)
    check('cmd == "equip" || cmd == "unequip"' in p and "MercEquipFromBag(cn, *st, p1, p2, p3, slot, \"player\"" in p and
          "MercEquipUnequip(cn, *st, slot, page, hasBag ? p1 : -1, hasBag ? p2 : -1, hasBag ? p3 : -1, \"player\"" in p,
          "W19", "player protocol EQUIP/UNEQUIP calls the shared core (owner = connection's character)")
    c = body(mgr, "bool MercenaryHandleChat(", 16000)
    check('cmd == "equip" || cmd == "unequip"' in c and '"chat", msg, why' in c, "W20", "/merc equip|unequip chat path uses the shared core")
    a = body(mgr, "std::string MercenaryAdminCommand(", 26000)
    i_eq = a.find("if (cmd == \"equip\" || cmd == \"unequip\")")
    i_hire = a.find("if (cmd == \"hire\")")
    check(0 <= i_eq < i_hire and "MercEquipFromBag(cn, *st, p1, p2, p3, slot, \"admin\"" in a,
          "W21", "GM admin EQUIP/UNEQUIP path uses the shared core")
    check('if (cmd == "equip" || cmd == "unequip")' in mgr, "W22", "protocol commands parsed")
    d = body(mgr, "bool MercenaryHandlePlayerProtocol(", 40000)
    check("PLAYER_EQUIP" in d and "Audit(ok ? \"PLAYER_EQUIP\" : \"PLAYER_EQUIP_DENY\"" in d,
          "W23", "player equip success/deny is audited")

    # 6. active-only + validation + atomic persistence
    e = body(mgr, "bool MercEquipFromBag(", 9000)
    u = body(mgr, "bool MercEquipUnequip(", 9000)
    check("st.row.state != MERC_STATE_ACTIVE" in e and "st.row.state != MERC_STATE_ACTIVE" in u,
          "W24", "both directions require state == MERC_STATE_ACTIVE (dead/none/archive rejected)")
    check("IsTransferableItemType" in e or "MercEquipValidateItem(" in e,
          "W25", "equip path validates item type/wear/class/level/flags via MercEquipValidateItem")
    v = body(mgr, "bool MercEquipValidateItem(", 3000)
    check("IA2_NOTMOVE" in v and "IA2_CANNOTUSE" in v and "IA2_SEAL_NOR" in v and "IA2_SEAL_SPC" in v and
          "GetNeed3Lv()" in v and "GetClassWarriorAble()" in v and "GetClassWizardAble()" in v and
          "GetClassClericAble()" in v and "GetClassThiefAble()" in v,
          "W26", "validate: immovable/quest flags, Need3_lv level, per-merc-class able checks")
    check("MercenaryEquipPolicy::ValidWireSlot(reqSlot)" in e and
          "if (p1 < 0 || p1 > 2 || p2 < 0 || p2 > 2 || p3 < 0 || p3 > 7)" in e,
          "W27", "bag cell p1 0..2, p2 0..2, p3 0..7 + wire slot 1..8 validated server-side")
    check("c.inventory=0x" in mgr and "m.eq1=%d" in mgr and "m.hp=%d" in mgr and "m.updated_at=NOW()" in mgr,
          "W28", "single multi-table UPDATE writes mercenary eq1..eq8+hp+updated_at AND chr_info.inventory")
    check("WHERE m.owner_name='%s' AND m.merc_class=%d AND m.state IN (1,2) AND c.name='%s'" in mgr,
          "W29", "persistence is scoped to owner+class+active/dead state and the same chr_info row")
    check("if (SQL_SUCCEEDED(SQLRowCount(s.h, &cnt)) && cnt == 0)" in mgr,
          "W30", "0-affected-rows is treated as failure (no silent fake success)")
    check("const bool noOp = bad" not in mgr and "oldRow.eq[slot] == src.item_no && memcmp(&oldAttr, &src, sizeof(ItemAttr)) == 0" in mgr,
          "W31", "identical-item swap short-circuited before SQL (avoids false 0-row failure)")
    check("SendServerEachItem(&pos, &ch->inv[p1][p2][p3], cn)" in e and "SendServerEachItem(&pos, &ch->inv[bp1][bp2][bp3], cn)" in u,
          "W32", "both directions send the changed bag cell to the owner (normal item update packet)")
    check("st.dirty = false;" in e and "st.lastPersistTick = timeGetTime();" in e and
          "st.dirty = false;" in u and "st.lastPersistTick = timeGetTime();" in u,
          "W33", "periodic mercenary row save is kept in step (dirty cleared after atomic write)")
    check("SaveMercEquipAttrs()" in e and "SaveMercEquipAttrs()" in u and "mercenary-equip-attrs.dat" in mgr,
          "W34", "exact ItemAttr sidecar saved for worn (possibly used/enhanced) items")

    # 7. stats + DETAIL
    det = body(mgr, "std::string PlayerDetailText(", 3000)
    check('";df="' in det and '";atk="' in det and '";wt="' in det, "W35", "compact DETAIL emits df/atk/wt")
    check("MercEquipDefenceBonus" in body(mgr, "int MercEquipDefenceFor(", 500) or
          "MercEquipDefenceBonus(row)" in body(mgr, "int MercEquipDefenceFor(", 500), "W36", "DEF = base + sum GetAR_or_DH() (armor AC, same as player CalcNewAc)")
    check("MercEquipAttackTotal(st->row)" in body(mgr, "int MercenaryGetAttackPower(", 1200) and
          "MercEquipAttackRandom(st->row)" in body(mgr, "int MercenaryGetAttackPower(", 1200),
          "W37", "mercenary attack power adds equipment damage total/random")
    check("int MercenaryGetDefenceValue(" in mgr and "return MercEquipDefenceFor(st->row);" in body(mgr, "int MercenaryGetDefenceValue(", 500),
          "W38", "mercenary defence hook uses equipment-inclusive formula")
    check("GetPlusLife()" in body(mgr, "int MaxHpFor(", 600), "W39", "MaxHpFor adds equipment GetPlusLife()")
    check("MercEquipApplyHpCap(st, oldMax, newMax, oldEntHp, oldEntMax)" in e and
          "MercEquipApplyHpCap(st, oldMax, newMax, oldEntHp, oldEntMax)" in u,
          "W40", "both directions adjust live entity HP cap (damage-preserving)")

    # 8. client DETAIL parser + UI display
    pd = body(merc, "void ParseDetailCompact(", 6000)
    check('else if (k == "df") g_d.def = atoi' in pd and 'else if (k == "atk") g_d.atk = atoi' in pd and
          'else if (k == "wt") g_d.wt = atoi' in pd,
          "W41", "client ParseDetailCompact consumes df/atk/wt")
    check("g_d.def > 0 ? g_d.def : MercDefFor(g_d.cls, g_d.lv)" in merc and "g_d.atk > 0" in merc,
          "W42", "client displays server df/atk and falls back for an older server")
    rc = body(merc, "void RenderClass()", 24000)
    check("kMercSlotLocal[8]" in merc and "kMercSlotLocal[i]" in rc and "DrawEquipSlotRef(" in rc and
          "for (int i = 0; i < 8; ++i)" in rc and "g_d.eq[i]" in rc and "kEqNames[hoverSlot]" in rc and
          "DrawEquipSlotRef(HDC" in merc and "{152, 56, 34, 34}" in merc and "{264, 56, 34, 34}" in merc and
          "{25, 121, 39, 38}" in merc and "{254, 156, 36, 36}" in merc and "{196, 148, 34, 34}" in merc and
          "{70, 121, 39, 38}" in merc and "{28, 65, 39, 38}" in merc and "{67, 65, 39, 38}" in merc,
          "W43", "player-facing compact merc window renders 8 equipment slots (kMercSlotLocal eq1..eq8 order)")
    check("ClassEquipSlotHit(int lx, int ly)" in merc and "GmPanelEquipSlotHit(int lx, int ly)" in merc,
          "W44", "hit-tests exist for both chip rows")
    ms = body(merc, "int GmDevMercEquipSlotMaskForItem(int itemNo)", 1200)
    check("MercenaryEquipPolicy::SlotForWear(GetItemAttr(itemNo, 500))" in ms and
          "MercenaryEquipPolicy::Accessory1" in ms and "(1 << MercenaryEquipPolicy::Accessory2)" in ms,
          "W45", "client legal-slot mask uses the shared wear mapping; accessory => eq7|eq8 bits")
    check('g_status.find("正在读取")' in merc or "GmDevMercHandleServerReply" in merc,
          "W46", "player protocol reply handler present")
    hr = body(merc, "void GmDevMercHandleServerReply(", 3500)
    check('p.compare(0, 3, "OK ") == 0 || p.compare(0, 4, "ERR ") == 0' in hr and "Refresh(false);" in hr and "RefreshPlayer(false);" in hr,
          "W47", "OK/ERR reply refreshes merc DETAIL + player while the window is open")

    # 9. task-170 hotfix (after shared E2E): protocol wire slot is 1..8, while
    #    row.eq[] / MercenaryEquipPolicy indices are 0-based.  Both cores must
    #    convert at the boundary exactly once (wire 4 => eq4/armor, not eq5).
    fb = body(mgr, "bool MercEquipFromBag(", 7000)
    uq = body(mgr, "bool MercEquipUnequip(", 8000)
    check("MercenaryEquipPolicy::ValidWireSlot(reqSlot)" in fb and
          "MercenaryEquipPolicy::WireToIndex(reqSlot)" in fb and
          "ResolveTargetSlot(wearSlot, reqIndex," in fb and
          "ResolveTargetSlot(wearSlot, reqSlot," not in fb,
          "W48", "EQUIP converts wire slot 1..8 -> 0-based reqIndex before ResolveTargetSlot (-1 auto kept; slot=0 rejected)")
    check("bool MercEquipUnequip(int cn, OwnerState &st, int wireSlot," in mgr and
          "MercenaryEquipPolicy::ValidWireSlot(wireSlot)" in uq and
          "const int slot = MercenaryEquipPolicy::WireToIndex(wireSlot);" in uq and
          "const int oldId = st.row.eq[slot];" in uq and "st.row.eq[slot] = 0;" in uq,
          "W49", "UNEQUIP converts wire slot 1..8 -> 0-based eq index (wire 4 => eq[3] armor; wire 8 => eq[7])")
    ph = read("服务端/Library/Shared/MercenaryEquipPolicy.h")
    check("inline bool ValidWireSlot(int slot1) { return slot1 >= 1 && slot1 <= 8; }" in ph and
          "inline int WireToIndex(int slot1) { return slot1 - 1; }" in ph,
          "W50", "shared policy exposes 1-based ValidWireSlot + WireToIndex")
    check("slot=1..8" in mgr or "1..8" in mgr,
          "W51", "protocol/docs use 1..8 wire slot; server core converts before indexing")
    # task-173 user requirement: the mercenary equipment slots must mirror the
    # player's native layout -- right four = main-hand weapon (top-left), head
    # (top-right), body (middle), offhand/shield (bottom-right); left column =
    # accessory x2, necklace, shoes.  Data/wire mapping (eq1..eq8) is unchanged.
    sl = merc[merc.index("const MercRect kMercSlotLocal[8]"):]
    sl = sl[:sl.index("};")]
    check("eq1 main-hand weapon" in sl and "eq2 offhand/shield" in sl and "eq3 head/helmet" in sl and
          "eq4 body/armor" in sl and "eq5 necklace" in sl and "eq6 shoes" in sl and
          "eq7 accessory1" in sl and "eq8 accessory2" in sl and
          sl.index("eq1 main-hand") < sl.index("eq2 offhand") < sl.index("eq3 head") <
          sl.index("eq4 body") < sl.index("eq5 necklace") < sl.index("eq6 shoes") <
          sl.index("eq7 accessory1") < sl.index("eq8 accessory2") and
          "{152, 56, 34, 34}" in sl and "{254, 156, 36, 36}" in sl and
          "{264, 56, 34, 34}" in sl and "{196, 148, 34, 34}" in sl and
          "{25, 121, 39, 38}" in sl and "{70, 121, 39, 38}" in sl and
          "const char *kEquipCh2[8] = {\"主手\", \"副手\", \"头\", \"身\", \"项链\", \"鞋\", \"饰\", \"饰\"}" in merc and
          "const char *kEqNames[8] = {\"主手\", \"副手\", \"头\", \"身\", \"项链\", \"鞋\", \"饰品1\", \"饰品2\"}" in merc,
          "W52", "UI: right four = main-hand/top-left, head/top-right, body/middle, offhand/bottom-right; left = acc x2, necklace, shoes; labels 主手/副手/头/身/项链/鞋")
    # task-173: local class-limitation UI check uses the same CItem flags as the
    # server (Warrior / Wizard / Cleric / Thief); server remains authoritative.
    mc = body(merc, "bool MercItemClassAllowed(int cls, int itemNo)", 900)
    check("GetClassWarriorAble()" in mc and "GetClassWizardAble()" in mc and
          "GetClassClericAble()" in mc and "GetClassThiefAble()" in mc,
          "W53", "client class-limit helper reads CItem Warrior/Wizard/Cleric/Thief flags")
    check("MercItemClassAllowed(g_d.cls, g_selItem)" in b and "MercItemClassAllowed(g_d.cls, g_dragItem)" in b and
          "MercItemClassAllowed(clsNow, itemNo)" in b and "classBad" in rc and "职业限定" in rc and
          "不适用于%s佣兵（职业限定）" in b,
          "W54", "drag/click double-click and hover UI reject class-mismatched items locally with red frame + message (server still authoritative)")

    print("\nMercenaryEquip wiring test: %d passed, %d failed" % (PASS, FAIL))
    if FAIL:
        print("RESULT: FAIL")
        return 1
    print("RESULT: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
