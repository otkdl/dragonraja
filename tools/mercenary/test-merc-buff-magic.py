#!/usr/bin/env python3
# task-157 MERC-BUFF-MAGIC offline source-contract test.
#
# Pure stdlib; no server/DB/client touched.  It pins:
#   * the friendly-group policy header (1x/2x/3x only),
#   * the execute-stage and result-stage MapServer gates,
#   * the client min-distance exemption scoped to friendly mercenary targets,
#   * no changes to the attack/PvP/NPC magic branches.
#
# Usage:  python tools\mercenary\test-merc-buff-magic.py
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
BM = os.path.join(REPO, "服务端", "Mapserver", "HigherLayers", "BattleManager.cpp")
EFFECT = os.path.join(REPO, "服务端", "Client", "Debug", "Effect.cpp")
POLICY = os.path.join(REPO, "服务端", "Library", "Shared", "MercenaryMagicPolicy.h")

RESULTS = []


def check(name, cond, detail=""):
    RESULTS.append((name, bool(cond)))
    print(("PASS " if cond else "FAIL ") + name + ((" :: " + detail) if detail else ""))
    return bool(cond)


def read(path):
    raw = open(path, "rb").read()
    try:
        return raw.decode("utf-8")
    except UnicodeDecodeError:
        return raw.decode("gb18030", "replace")


def main():
    bm = read(BM)
    effect = read(EFFECT)
    policy = read(POLICY)

    check("P01 policy header exists", os.path.isfile(POLICY))
    check("P02 policy accepts recovery/protection/assistance (1x/2x/3x)",
          "nGroup == 1 || nGroup == 2 || nGroup == 3" in policy)
    check("P03 policy has no harmful/extra group branch",
          "nGroup == 4" not in policy and "nGroup == 5" not in policy and "nGroup == 6" not in policy)
    check("P04 policy documents mercenary rule", "mercenary" in policy.lower())

    # Execute-stage gate in FilterMagic: mercenary only friendly; plain NPC keeps old rule.
    fm = bm.split("bool CBattleManager::FilterMagic(", 1)[1].split("\nbool CBattleManager::", 1)[0]
    check("S01 FilterMagic includes policy header",
          '#include "../../Library/Shared/MercenaryMagicPolicy.h"' in bm)
    check("S02 FilterMagic special-cases MercenaryIsEntity", "if (MercenaryIsEntity(pTarget))" in fm)
    check("S03 FilterMagic allows only friendly magic types for mercenary",
          "if (!MercenaryMagicPolicy::IsFriendlyMagicType(Magic_Ref[nMagic].magic_Type))" in fm)
    check("S04 FilterMagic blocks disallowed mercenary magic (returns false with message)",
          "pCaster->Message(MK_NORMAL, 1, 17);" in fm and "return false;" in fm)
    check("S05 FilterMagic keeps beneficial magic rejected on non-mercenary NPC",
          "else if (!IsHarmfulMagic(nMagic))" in fm)
    check("S06 FilterMagic still rejects non-harmful NPC via original message", "pCaster->Message(MK_NORMAL, 1, 17);" in fm)

    # Result-stage gate in FilterPlayerMagicResult: mercenary friendly passes; dead rejected by IsBugMon.
    fr = bm.split("bool CBattleManager::FilterPlayerMagicResult(", 1)[1].split("\nbool CBattleManager::", 1)[0]
    check("S07 FilterPlayerMagicResult allows friendly mercenary through NPC gate",
          "if (!(MercenaryIsEntity(pTarget) &&" in fr and
          "MercenaryMagicPolicy::IsFriendlyMagicType(nType)))" in fr)
    check("S08 FilterPlayerMagicResult keeps plain-NPC Race rules inside else",
          "switch (pTarget->Race)" in fr and "case HUMAN:      return false;" in fr)
    check("S09 FilterPlayerMagicResult keeps IsBugMon alive check (dead mercenary rejected)",
          "if (!IsBugMon(pCaster, pTarget) && nMagic != RELIEF_AUTHORITY)  return false;" in fr)
    check("S10 FilterPlayerMagicResult keeps colleague harmful check",
          "return (IsHarmfulMagic(nMagic) && IsColleague(pCaster, pTarget)) ? false:true;" in fr)

    # Attack / PvP / other NPC behaviour unchanged.
    check("S11 FilterAttack still blocks players attacking mercenaries",
          "if (pTarget->IsNpc() && MercenaryIsEntity(pTarget)) return false;" in bm)
    check("S12 IsApply unchanged (protection stack rules still apply)",
          "case 21:" in bm and "if (pTarget->dwNormalProtect > 0)" in bm)
    check("S13 IsHarmfulMagic unchanged (4x/5x only)",
          "case 4:" in bm.split("bool CBattleManager::IsHarmfulMagic(", 1)[1].split("bool CBattleManager::", 1)[0])
    check("S14 IsColleague unchanged (mercenary is not a player/tamed NPC colleague)",
          "if (!pCaster->IsPlayer() || !(pTarget->IsPlayer() || pTarget->IsTamedNpc()))" in bm)

    # Client: only the legacy 2-tile point-blank check is lifted, only for friendly merc target.
    check("C01 client includes mercenary visual helper", '#include "GmDevMercVisual.h"' in effect)
    check("C02 client computes friendly mercenary target", "const bool bMercFriendlyTarget =" in effect)
    check("C03 client identifies mercenary via shared helper",
          "GmDevMercVisual_IsMercenary(g_GameInfo.lpcharacter)" in effect)
    check("C04 client restricts exemption to 1x/2x/3x magic groups",
          "nMercMagicType / 10 >= 1 && nMercMagicType / 10 <= 3" in effect)
    check("C05 client only lifts the minimum-distance gate for friendly mercenary targets",
          "if ( !bMercFriendlyTarget && g_GameInfo.nSelectedSpriteType != SPRITETYPE_ITEM" in effect)
    check("C06 client still enforces TILE_SIZE*2 for every other target",
          "if ( sqrt(pow(Hero->x - x, 2) + pow(Hero->y - y, 2)) < TILE_SIZE*2 )" in effect)
    check("C07 client still enforces avail_Range before execute",
          "if( g_lpMT[Hero->excute_MagicNum].avail_Range != 0 )" in effect)
    check("C08 client still sends real target id to server",
          "packet.u.magic.client_magic_execute.idTarget = WORD(pTarget->id);" in
          read(os.path.join(REPO, "服务端", "Client", "Debug", "BattleMgr.cpp")))

    # Server HP persistence already provided by MercenaryTick; buff expiry by CMagicState::Recovery.
    mgr = read(os.path.join(REPO, "服务端", "Mapserver", "HigherLayers", "MercenaryManager.cpp"))
    check("S15 MercenaryTick syncs live HP into row and marks dirty",
          "if (st.row.hp != merc->Hp)" in mgr and "st.row.hp = merc->Hp;" in mgr and "st.dirty = true;" in mgr)
    check("S16 MercenaryTick persists dirty owner rows", "if (st.dirty && now - st.lastPersistTick >= 3000)" in mgr)
    check("S17 MagicState::Recovery clears protection timers",
          "if (dwNormalProtect < dwNow)  dwNormalProtect = 0;" in
          read(os.path.join(REPO, "服务端", "Mapserver", "HigherLayers", "MagicState.cpp")))
    check("S18 BattleManager::Elapse ticks Recovery for NPCs too",
          "for (int j = NPC_LIST_START; j < MAX_NPC_LIST; ++j)" in bm and
          "::CheckCharacterCondition(pTemp);" in bm)

    ok = all(c for _, c in RESULTS)
    print("\n%d checks, %d failures" % (len(RESULTS), sum(1 for _, c in RESULTS if not c)))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
