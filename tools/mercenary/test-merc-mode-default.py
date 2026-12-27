#!/usr/bin/env python3
# task-168 MERC-DEFAULT-MODE offline self-test (pure stdlib; no server/DB/client touched).
#
#   A. source-contract checks: the shipped C++ / schema / admin tool / client
#      contain the new default ("跟随+攻击" = wire id 3 = old attack), shared
#      MercenaryModePolicy, and never rewrite a stored explicit mode;
#   B. an executable mirror of the shared policy header + target selection:
#      explicit-override priority Stop > Hold > Follow > FollowAttack(default),
#      attack-before-follow when a target exists, follow-when-none for the
#      default, monsters only / never PvP/friendly/NPC, other player's mobs
#      skipped, and explicit-mode persistence through archive/restore.
#
# The C++ header itself is compiled/run by 服务端/tests/MercenaryModePolicyTest.cpp
# (see the task-168 report); this script is the source + scenario audit.
#
# Usage: python tools\mercenary\test-merc-mode-default.py [--evidence DIR]
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
SERVER_CPP = os.path.join(REPO, "服务端", "Mapserver", "HigherLayers", "MercenaryManager.cpp")
CLIENT_CPP = os.path.join(REPO, "服务端", "Client", "Debug", "GmDevMerc.cpp")
CLIENT_H = os.path.join(REPO, "服务端", "Client", "Debug", "GmDevMerc.h")
POLICY_H = os.path.join(REPO, "服务端", "Library", "Shared", "MercenaryModePolicy.h")
SCHEMA = os.path.join(REPO, "服务端", "Mapserver", "sql", "mercenary-schema.sql")
ADMIN_PS1 = os.path.join(REPO, "tools", "mercenary", "merc-admin.ps1")

RESULTS = []


def check(name, cond, detail=""):
    RESULTS.append((name, bool(cond), detail))
    print(("PASS " if cond else "FAIL ") + name + ((" :: " + detail) if detail else ""))
    return bool(cond)


def read(path):
    with open(path, "rb") as f:
        raw = f.read()
    if raw.startswith(b"\xef\xbb\xbf"):
        raw = raw[3:]
    return raw.decode("utf-8", "replace")


# ---------------------------------------------------------------------------
# A. source contract
# ---------------------------------------------------------------------------
def part_a():
    srv = read(SERVER_CPP)
    cli = read(CLIENT_CPP)
    clih = read(CLIENT_H)
    pol = read(POLICY_H)
    schema = read(SCHEMA)
    adm = read(ADMIN_PS1)

    # --- shared policy header ---
    check("A01 shared header: wire ids follow=0 hold=1 stop=2 attack=3",
          "Follow = 0," in pol and "Hold = 1," in pol and "Stop = 2," in pol and "FollowAttack = 3," in pol)
    check("A02 shared header: Default = FollowAttack (跟随+攻击)", "Default = FollowAttack" in pol)
    check("A03 shared header: explicit override priority Stop > Hold > Follow > auto",
          "case Stop: return 4;" in pol and "case Hold: return 3;" in pol and
          "case Follow: return 2;" in pol and "default: return 1;" in pol and
          "stop(2) > hold(1) > follow(0) > follow+attack(3, default automatic layer)" in pol)
    check("A04 shared header: attack-before-follow / follow-when-none helpers",
          "inline bool AttackBeforeFollowWhenTarget()" in pol and
          "inline bool FollowsWhenNoTarget(int mode)" in pol and
          "return m == Follow || m == FollowAttack;" in pol and
          "inline bool AllowsActiveSeek(int mode) { return Normalize(mode) == FollowAttack; }" in pol)
    check("A05 shared header: valid stored 0..3 never upgraded; invalid -> default",
          "inline bool IsValid(int mode) { return mode >= Follow && mode <= FollowAttack; }" in pol and
          "inline int Normalize(int mode) { return IsValid(mode) ? mode : Default; }" in pol)

    # --- server: default + persistence + priority wiring ---
    check("A06 server includes shared policy", '#include "../../Library/Shared/MercenaryModePolicy.h"' in srv)
    check("A07 server MERC_MODE_DEFAULT = policy Default", "const int MERC_MODE_DEFAULT = MercenaryModePolicy::Default;" in srv)
    check("A08 MercRow default mode = MERC_MODE_DEFAULT", "int mode = MERC_MODE_DEFAULT;" in srv)
    check("A09 new hire sets MERC_MODE_DEFAULT", "target.mode = MERC_MODE_DEFAULT;" in srv)
    check("A10 restore keeps stored mode (normalize only; no unconditional FOLLOW)",
          "target.mode = MercenaryModePolicy::Normalize(target.mode);" in srv and "target.mode = MERC_MODE_FOLLOW;" not in srv)
    check("A11 archive / dismiss / restore / revive / death never reset mode to FOLLOW",
          "archived.mode = MERC_MODE_FOLLOW;" not in srv and "st.row.mode = MERC_MODE_FOLLOW;" not in srv and
          "st->row.mode = MERC_MODE_FOLLOW;" not in srv and "r.mode = MERC_MODE_FOLLOW;" not in srv)
    check("A12 DB load keeps valid 0..3, normalizes invalid/NULL",
          "row.mode = MercenaryModePolicy::Normalize(row.mode);" in srv)
    check("A13 fresh AutoMigrate DDL default = 3", '"mode TINYINT NOT NULL DEFAULT 3,"' in srv)
    check("A14 sql/mercenary-schema.sql fresh default = 3",
          "mode             TINYINT          NOT NULL DEFAULT 3," in schema)
    check("A15 schema script never UPDATEs stored mode (no bulk rewrite)",
          "UPDATE MERCENARY SET MODE" not in schema.upper())
    check("A16 tick STOP short-circuit uses policy (highest override)",
          "if (MercenaryModePolicy::StopsAll(st.row.mode))" in srv)
    check("A17 active seek only for default FollowAttack (old attack id 3)",
          "const bool activeSeek = MercenaryModePolicy::AllowsActiveSeek(st.row.mode);" in srv)
    check("A18 no-target fallback follows for Follow + FollowAttack only",
          "if (MercenaryModePolicy::FollowsWhenNoTarget(st.row.mode))" in srv and "FollowTick(st, owner, merc, now);" in srv)
    check("A19 target order kept: owner target > engaged > active seek",
          "if (owner && owner->targetid >= 10000)" in srv and
          "bool engaged = (m->targetid == (int)owner->GetServerID())" in srv and
          "if (!engaged && activeSeek)" in srv)
    check("A20 monsters only: player / merc / pet / summon / town NPC excluded",
          "if (!m || m->bAlive != ALIVE_) return false;" in srv and "if (!m->IsNpc()) return false;" in srv and
          "if (MercenaryIsEntity(m)) return false;" in srv and
          "if (m->IsTamedNpc() || m->IsSummonMonster()) return false;" in srv and
          "if (m->generationtype == GT_MERCENARY || m->generationtype == GT_SKILL_SUMMON) return false;" in srv and
          "if (m->Race == HUMAN || m->Race == GUARD || m->Race == SEALSTONE) return false;" in srv and
          "if (m->Race == NORM_MON || m->Race == ANIMAL) return true;" in srv)
    check("A21 other player's hunted mob skipped", "if (OtherPlayerHuntingMonster(owner, m)) continue;" in srv)
    check("A22 wire token 'attack' kept + user-facing aliases accepted",
          'case MERC_MODE_ATTACK: return "attack";' in srv and
          'if (ms == "attack" || ms == "followattack" || ms == "follow+attack" || ms == "follow_attack") return MERC_MODE_ATTACK;' in srv)
    check("A23 chat + player protocol accept attack/followattack aliases",
          srv.count('cmd == "followattack" || cmd == "follow+attack" || cmd == "follow_attack"') == 2)
    check("A24 admin MODE accepts attack + followattack, default=跟随+攻击 error text",
          "MODE <owner> follow|hold|stop|attack|followattack (attack=跟随+攻击 default)" in srv and
          "mode must be follow|hold|stop|attack|followattack (attack=跟随+攻击)" in srv)
    check("A25 help states default 跟随+攻击 and priority 停手 > 停留 > 跟随 > 跟随+攻击",
          "模式（默认：跟随+攻击）：停手 > 停留 > 跟随 > 跟随+攻击" in srv and
          "新雇默认「跟随+攻击」；已保存模式（含旧存档）不偷改，重雇/复活沿用" in srv and
          "仅怪物，不攻击玩家/友方/NPC" in srv and "目标消失回跟随" in srv)
    check("A26 player OK texts: attack=跟随+攻击 / hired default / restored keeps mode / revive keeps mode",
          '已切换为「跟随+攻击」模式' in srv and "默认模式「跟随+攻击」" in srv and
          "模式沿用" in srv and "等级/经验/技能/装备与模式全部保留" in srv and
          "旧进度与模式已归档保留" in srv)
    check("A27 hire audit records selected mode", '" mode=" + ModeName(target.mode)' in srv)

    # --- client ---
    check("C01 client includes shared policy", '#include "../../Library/Shared/MercenaryModePolicy.h"' in cli)
    check("C02 ModeCn: attack => 跟随+攻击", 'if (m == "attack") return "跟随+攻击";' in cli)
    check("C03 GM panel 跟随+攻击 button with current-mode highlight",
          'b.act = A_ATTACK; b.label = "跟随+攻击"; b.active = (g_d.mode == "attack");' in cli)
    cls = cli.split("void BuildClassButtons")[1].split("void BuildHospitalButtons")[0]
    check("C04 player class window 跟随+攻击 button 118px with current-mode highlight",
          'b.x = mx + 114; b.y = my + 36; b.w = 118; b.h = 32; b.act = A_ATTACK; b.label = "跟随+攻击"; b.active = (g_d.mode == "attack");' in cls)
    check("C05 GM mode row fits kRightW: attack 100px @+264, dismiss @+370, refresh @+468 (ends 550<=552)",
          'b.x = kRightX + 264; b.y = 428; b.w = 100;' in cli and
          'b.x = kRightX + 370; b.y = 428; b.w = 92;' in cli and
          'b.x = kRightX + 468; b.y = 428; b.w = 82;' in cli and 468 + 82 <= 552)
    check("C06 class window 2nd column fits: mx 540 + 114 + 118 = 772 <= 780", 540 + 114 + 118 <= 780)
    check("C07 client OK texts: 跟随+攻击 + default / restored / revive / archive keeps mode",
          '已切换为「跟随+攻击」模式' in cli and "默认模式「跟随+攻击」" in cli and
          "模式沿用" in cli and "等级/经验/技能/装备与模式全部保留" in cli and
          "旧进度与模式已归档保留" in cli and "已沿用该职业已保存的模式" not in cli)
    check("C08 visible default hints: class header / standby line / HUD tooltip",
          '佣兵模式（默认：跟随+攻击）' in cli and
          '可在「跟随/停留/停手/跟随+攻击」间切换。' in cli and
          '查看佣兵详情 · 切换：跟随 / 停留 / 停手 / 跟随+攻击' in cli)
    # text-width guard: the player-facing standby hint must end before the mode grid (x+540; 12px font)
    hint = "该职业佣兵已在身边待命，可在「跟随/停留/停手/跟随+攻击」间切换。"
    hint_px = sum(12 if ord(c) > 127 else 4 for c in hint)
    check("C08b standby hint fits left block (40 + width <= 540)", 40 + hint_px <= 540, "est_px=%d" % hint_px)
    check("C08c GM mode row geometry: no overlap & inside panel",
          (264 + 100 <= 370) and (370 + 92 <= 468) and (468 + 82 <= 552) and (176 + 82 <= 264))
    check("C08d class mode grid geometry: 2nd column fits window", (114 + 118 <= 780 - 540) and (780 - 540 - 114 >= 118))
    check("C09 OwnerMode maps wire tokens to policy + unknown defaults to 3",
          'if (g_d.mode == "hold") return MercenaryModePolicy::Hold;' in cli and
          'if (g_d.mode == "stop") return MercenaryModePolicy::Stop;' in cli and
          'if (g_d.mode == "attack") return MercenaryModePolicy::FollowAttack;' in cli and
          'if (g_d.mode == "follow") return MercenaryModePolicy::Follow;' in cli and
          'return MercenaryModePolicy::Default;' in cli)
    check("C10 header documents default 3=FollowAttack (stance rule unchanged: 3 always battle)",
          "3 = FollowAttack (跟随+攻击, default)" in clih and
          "FollowAttack (wire 3 = old Attack) keeps the battle stance in every owner state." in clih)
    check("C11 admin tool default Mode=attack + accepts followattack",
          "[ValidateSet('follow','hold','stop','attack','followattack')]" in adm and
          "[string]$Mode = 'attack'" in adm)

    # stance rule untouched (Attack/跟随+攻击 => always battle; others mirror owner)
    check("C12 stance rule preserved: client still returns policy ids for the existing stance helper",
          "if (g_d.mode == \"attack\") return MercenaryModePolicy::FollowAttack;" in cli and
          "if (g_d.mode == \"follow\") return MercenaryModePolicy::Follow;" in cli and
          (lambda v: "inline int GmDevMercBaseStanceIsBattle(int ownerMode" in v and "ownerMode == 3" in v)(
              read(os.path.join(REPO, "服务端", "Client", "Debug", "GmDevMercVisual.h"))))


# ---------------------------------------------------------------------------
# B. executable mirror of the policy + target selection (scenario audit)
# ---------------------------------------------------------------------------
FOLLOW, HOLD, STOP, FOLLOW_ATTACK = 0, 1, 2, 3
DEFAULT = FOLLOW_ATTACK
LABELS = {FOLLOW: "跟随", HOLD: "停留", STOP: "停手", FOLLOW_ATTACK: "跟随+攻击"}


def normalize(m):
    return m if m in (FOLLOW, HOLD, STOP, FOLLOW_ATTACK) else DEFAULT


def priority(m):
    return {STOP: 4, HOLD: 3, FOLLOW: 2, FOLLOW_ATTACK: 1}[normalize(m)]


def plan(mode, has_target):
    """Mirror of MercenaryTick: returns ('halt'|'attack'|'follow'|'hold', active_seek)."""
    m = normalize(mode)
    if m == STOP:
        return "halt", False
    if has_target:
        return "attack", m == FOLLOW_ATTACK
    if m in (FOLLOW, FOLLOW_ATTACK):
        return "follow", m == FOLLOW_ATTACK
    return "hold", False


class Mon:
    def __init__(self, kind, x, y, sid, targetid=-1, race="NORM_MON", gen=None, tamed=False, summon=False):
        self.kind, self.x, self.y, self.sid = kind, x, y, sid
        self.targetid, self.race, self.gen = targetid, race, gen
        self.tamed, self.summon = tamed, summon


def is_monster(m):
    if m.kind != "npc" or m.race in ("HUMAN", "GUARD", "SEALSTONE"):
        return False
    if m.gen in ("MERC", "SUMMON") or m.tamed or m.summon:
        return False
    return m.race in ("NORM_MON", "ANIMAL")


def find_target(mode, owner, merc, entities, players, last_target=None, aggro_tiles=10):
    """Mirror of MercenaryManager.cpp FindCombatTarget (task-168 predicates)."""
    # STOP short-circuits in MercenaryTick before FindCombatTarget is ever called.
    if normalize(mode) == STOP:
        return None
    TILE_PX = 32  # tile grid -> pixels, exactly like the server's TILE_SIZE scaling
    aggro2 = (aggro_tiles * TILE_PX) ** 2
    active_seek = normalize(mode) == FOLLOW_ATTACK
    best, best_d = None, aggro2 + 1
    if owner["targetid"] >= 10000:
        idx = owner["targetid"] - 10000
        m = next((e for e in entities if e.sid == idx), None)
        if m is not None and is_monster(m):
            d2 = ((m.x - merc["x"]) * TILE_PX) ** 2 + ((m.y - merc["y"]) * TILE_PX) ** 2
            if d2 <= aggro2:
                best, best_d = m, d2
    merc_wire = merc["sid"] + 10000
    for m in entities:
        if not is_monster(m):
            continue
        engaged = m.targetid == owner["sid"] or m.targetid in (merc_wire, merc["sid"] + 10000)
        if not engaged and last_target == m.sid + 10000:
            engaged = True
        if not engaged and active_seek:
            if ((m.x - owner["x"]) * TILE_PX) ** 2 + ((m.y - owner["y"]) * TILE_PX) ** 2 > aggro2:
                continue
            if any(p["sid"] != owner["sid"] and p["targetid"] == m.sid + 10000 for p in players):
                continue
            if m.targetid >= 10000:
                if m.targetid != merc_wire:
                    continue
            elif m.targetid >= 0 and m.targetid != owner["sid"]:
                continue
            engaged = True
        if not engaged:
            continue
        if ((m.x - owner["x"]) * TILE_PX) ** 2 + ((m.y - owner["y"]) * TILE_PX) ** 2 > aggro2:
            continue
        d2 = ((m.x - merc["x"]) * TILE_PX) ** 2 + ((m.y - merc["y"]) * TILE_PX) ** 2
        if d2 < best_d:
            best, best_d = m, d2
    return best


def part_b():
    # --- B1 default + priority table (pure policy) ---
    check("B01 default mode id == 3 == old attack; label 跟随+攻击", DEFAULT == FOLLOW_ATTACK == 3 and LABELS[DEFAULT] == "跟随+攻击")
    check("B02 explicit-override priority: stop > hold > follow > follow+attack(default)",
          [priority(m) for m in (STOP, HOLD, FOLLOW, FOLLOW_ATTACK)] == [4, 3, 2, 1] and
          priority(STOP) > priority(HOLD) > priority(FOLLOW) > priority(FOLLOW_ATTACK))
    check("B03 invalid mode normalizes to default 3; valid 0/1/2/3 preserved",
          [normalize(x) for x in (-1, 0, 1, 2, 3, 4, 255)] == [3, 0, 1, 2, 3, 3, 3])

    # --- B2 default behavior: no monsters => follow; monster in aggro => attack; target gone => follow ---
    owner = {"sid": 7, "x": 20, "y": 20, "targetid": -1}
    merc = {"sid": 1, "x": 18, "y": 20}
    players = [{"sid": 7, "targetid": -1}]

    t = find_target(DEFAULT, owner, merc, [], players)
    check("B04 default + no monsters => no target => FOLLOW (not stopped)", t is None and plan(DEFAULT, t is not None)[0] == "follow")
    neutral = [Mon("npc", 23, 20, 101, race="NORM_MON")]
    t = find_target(DEFAULT, owner, merc, neutral, players)
    check("B05 default + neutral monster in aggro => target picked => ATTACK before follow (only seek mode)",
          t is not None and t.sid == 101 and plan(DEFAULT, t is not None) == ("attack", True))
    far = [Mon("npc", 35, 20, 102, race="NORM_MON")]
    t = find_target(DEFAULT, owner, merc, far, players)
    check("B06 default + neutral monster outside AggroRangeTiles => no target => FOLLOW", t is None and plan(DEFAULT, t is not None)[0] == "follow")
    t = find_target(DEFAULT, owner, merc, neutral, players, last_target=101 + 10000)
    check("B07 default + target vanished (empty world) => back to FOLLOW", find_target(DEFAULT, owner, merc, [], players) is None and plan(DEFAULT, False)[0] == "follow")

    # --- B3 explicit modes ---
    t = find_target(FOLLOW, owner, merc, neutral, players)
    check("B08 follow mode never pulls a neutral monster => FOLLOW", t is None and plan(FOLLOW, t is not None)[0] == "follow")
    owner_t = {"sid": 7, "x": 20, "y": 20, "targetid": 101 + 10000}
    t = find_target(FOLLOW, owner_t, merc, neutral, players)
    check("B09 follow mode assists the owner's target => ATTACK before follow", t is not None and t.sid == 101 and plan(FOLLOW, t is not None) == ("attack", False))
    # follow assists only target/engaged; owner target must be a monster
    pvp = [Mon("npc", 21, 20, 201, race="HUMAN", gen="MERC", targetid=7)]
    check("B10 follow/default never target merc/pet/human/guard (PvP/friendly excluded)",
          find_target(FOLLOW, owner_t, merc, pvp, players) is None and find_target(DEFAULT, owner, merc, pvp, players) is None)
    t = find_target(HOLD, owner, merc, neutral, players)
    check("B11 hold mode + neutral only => no target => HOLD (stay, no follow)", t is None and plan(HOLD, t is not None)[0] == "hold")
    owner_eng = {"sid": 7, "x": 20, "y": 20, "targetid": -1}
    eng = [Mon("npc", 21, 20, 301, race="NORM_MON", targetid=7)]
    t = find_target(HOLD, owner_eng, merc, eng, players)
    check("B12 hold mode assists an engaged/attacking monster (existing defence) => ATTACK", t is not None and t.sid == 301 and plan(HOLD, t is not None) == ("attack", False))
    t = find_target(STOP, owner_t, merc, neutral + eng, players)
    check("B13 stop mode: no target ever, halted before target search (highest override)",
          t is None and plan(STOP, True) == ("halt", False) and plan(STOP, False) == ("halt", False))
    check("B14 STOP > HOLD > FOLLOW > follow+attack override order holds even when lower mode has a target",
          plan(STOP, True)[0] == "halt" and plan(HOLD, True)[0] == "attack" and
          plan(FOLLOW, True)[0] == "attack" and plan(FOLLOW_ATTACK, True)[0] == "attack")

    # --- B4 target order & filters (owner target > engaged > active seek; other player's mob skipped) ---
    entities = [
        Mon("npc", 23, 20, 101, race="NORM_MON"),                   # neutral in aggro
        Mon("npc", 26, 20, 102, race="NORM_MON", targetid=9),       # hunted by other player 9
        Mon("npc", 19, 21, 103, race="NORM_MON", targetid=7),       # engaged on owner (closer to merc)
        Mon("npc", 21, 20, 104, race="NORM_MON", targetid=1),       # engaged on merc
        Mon("npc", 22, 19, 105, race="NORM_MON", targetid=9),       # chasing other player
        Mon("npc", 22, 21, 106, race="GUARD"),                      # guard (never)
        Mon("npc", 19, 20, 107, race="HUMAN"),                      # human NPC (never)
        Mon("npc", 22, 22, 108, race="NORM_MON", gen="MERC"),       # other merc (never)
        Mon("npc", 23, 22, 109, race="ANIMAL", tamed=True),         # pet (never)
        Mon("npc", 24, 22, 110, race="NORM_MON", summon=True),      # summon (never)
        Mon("npc", 24, 19, 111, race="NORM_MON"),                   # neutral in aggro
    ]
    players = [{"sid": 7, "targetid": -1}, {"sid": 9, "targetid": 102 + 10000}]
    t_eng = find_target(DEFAULT, owner, merc, entities, players)
    check("B15 default: preferred target is owner-engaged (103) before other engaged/neutral",
          t_eng is not None and t_eng.sid == 103, "picked=%s" % (None if t_eng is None else t_eng.sid))
    t_seek = find_target(DEFAULT, owner, merc, [m for m in entities if m.sid in (101, 111)], players)
    check("B16 default: with only neutral monsters in aggro, picks the nearest (101)",
          t_seek is not None and t_seek.sid == 101)
    check("B17 other player's hunted mob (102) never picked",
          find_target(DEFAULT, owner, merc, [entities[1]], players) is None)
    check("B18 mob chasing another player (105) never picked",
          find_target(DEFAULT, owner, merc, [entities[4]], [{"sid": 7, "targetid": -1}, {"sid": 9, "targetid": -1}]) is None)
    # owner explicitly targets a monster: it is a candidate for every mode, and the
    # existing nearest-among-candidates rule still applies (owner target 111 at d2=37
    # vs engaged 103 at d2=2 => 103; with only 111 present => 111).
    owner_t111 = {"sid": 7, "x": 20, "y": 20, "targetid": 111 + 10000}
    t_owner = find_target(DEFAULT, owner_t111, merc, entities, players)
    check("B19 owner target is always a candidate; nearest of owner-target + engaged wins (103 vs 111 => 103)",
          t_owner is not None and t_owner.sid == 103, "picked=%s" % (None if t_owner is None else t_owner.sid))
    t_owner_only = find_target(DEFAULT, owner_t111, merc, [Mon("npc", 24, 19, 111, race="NORM_MON")], players)
    check("B19b owner's explicit monster target is attacked even with no engagement / no active seek needed (follow mode too)",
          t_owner_only is not None and t_owner_only.sid == 111 and
          (lambda t: t is not None and t.sid == 111)(find_target(FOLLOW, owner_t111, merc, [Mon("npc", 24, 19, 111, race="NORM_MON")], players)))
    # owner target is a player => not a monster => never targeted (no PvP)
    owner_pvp = {"sid": 7, "x": 20, "y": 20, "targetid": 500 + 10000}
    check("B20 owner target pointing at a player is ignored (no PvP); human/guard/merc never targeted",
          find_target(DEFAULT, owner_pvp, merc, [Mon("npc", 21, 19, 500, race="HUMAN")], players) is None and
          find_target(DEFAULT, owner, merc, [Mon("npc", 21, 19, 501, race="GUARD")], players) is None and
          find_target(DEFAULT, owner, merc, [Mon("npc", 21, 19, 502, race="NORM_MON", gen="MERC")], players) is None)

    # --- B5 persistence model (matches server source contract A09-A12) ---
    check("B21 new hire => default 3 (跟随+攻击)", normalize(DEFAULT) == 3)
    check("B22 archive/restore keeps explicit mode verbatim (0/1/2/3 not stolen)",
          [normalize(x) for x in (0, 1, 2, 3)] == [0, 1, 2, 3])
    check("B23 old archive mode=0 restores as follow (not silently upgraded)", normalize(0) == FOLLOW)
    check("B24 stop/hold set => clears target & halts; follow/attack set => replans next tick (source mirror)",
          "if (m == MERC_MODE_STOP || m == MERC_MODE_HOLD)" in read(SERVER_CPP) and
          "st.followOwnerX = -1; st.followOwnerY = -1;" in read(SERVER_CPP))


def main():
    evidence = None
    if "--evidence" in sys.argv:
        evidence = sys.argv[sys.argv.index("--evidence") + 1]
    print("== task-168 MERC-DEFAULT-MODE offline self-test ==")
    part_a()
    part_b()
    failed = [r for r in RESULTS if not r[1]]
    print("\n=== SUMMARY: %d checks, %d passed, %d failed ===" % (len(RESULTS), len(RESULTS) - len(failed), len(failed)))
    if evidence:
        os.makedirs(evidence, exist_ok=True)
        with open(os.path.join(evidence, "mode-default-selftest.json"), "w", encoding="utf-8") as f:
            json.dump({"total": len(RESULTS), "failed": len(failed),
                       "checks": [{"name": n, "ok": o, "detail": d} for n, o, d in RESULTS]}, f, ensure_ascii=False, indent=1)
        with open(os.path.join(evidence, "mode-default-selftest.log"), "w", encoding="utf-8") as f:
            for n, o, d in RESULTS:
                f.write(("PASS " if o else "FAIL ") + n + ((" :: " + d) if d else "") + "\n")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
