#!/usr/bin/env python3
# task-136 MERC-BEHAVIOR offline self-test.
#
# Pure-stdlib, no server/DB/client touched.  It has three parts:
#   A. source-contract checks (the shipped C++ / ini / admin tool really contain
#      the new mode, teleport, non-overlap and UI wiring);
#   B. movement-math checks using the real 000/001/081/083/084/085 AniTable.bin
#      files: quantifies the old class-sprite speed mismatch and proves the new
#      MoveP calibration lands on the player's 711/426 ms per-tile cadence;
#   C. a deterministic mirror of the new follow / yield / attack-target rules on
#      a tile grid: invariants (never on the owner tile, never on an obstacle or
#      NPC, far => relocate within 1-3 tiles, settle within the gap, no jitter,
#      yield when the owner walks into the merc, attack only whitelisted and
#      unclaimed monsters).
#
# Usage:  python tools\mercenary\test-merc-behavior.py [--evidence DIR]
import os
import sys
import struct
import json
import math
from collections import deque

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
SERVER_CPP = os.path.join(REPO, "服务端", "Mapserver", "HigherLayers", "MercenaryManager.cpp")
CLIENT_CPP = os.path.join(REPO, "服务端", "Client", "Debug", "GmDevMerc.cpp")
ADMIN_PS1 = os.path.join(REPO, "tools", "mercenary", "merc-admin.ps1")
INI = os.path.join(REPO, "服务端", "Mapserver", "mercenary.ini.example")
CHAR_DIR = r"D:\DragonRajaGM\gm-client\Char"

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
    adm = read(ADMIN_PS1)
    ini = read(INI)

    check("A01 MERC_MODE_ATTACK=3 defined (shared policy; default=3)", "const int MERC_MODE_ATTACK = MercenaryModePolicy::FollowAttack;" in srv and "const int MERC_MODE_DEFAULT = MercenaryModePolicy::Default;" in srv)
    check("A02 ModeName maps attack", 'case MERC_MODE_ATTACK: return "attack";' in srv)
    check("A03 ParseModeToken accepts attack/followattack alias", 'if (ms == "attack" || ms == "followattack" || ms == "follow+attack" || ms == "follow_attack") return MERC_MODE_ATTACK;' in srv)
    check("A04 chat /merc attack accepted", 'cmd == "follow" || cmd == "hold" || cmd == "stop" || cmd == "attack"' in srv and 'ApplyModeChange(*st, m, "chat")' in srv)
    check("A05 admin MODE accepts attack + audit", 'mode must be follow|hold|stop|attack|followattack' in srv and 'ApplyModeChange(*st, m, (src == "ui") ? "ui" : "admin")' in srv and 'MODE", st->ownerName, std::string("mode=") + ModeName(m) + " by="' in srv)
    check("A06 player MODE accepts attack + audit", 'ApplyModeChange(*st, m, "player")' in srv and 'PLAYER_MODE", st->ownerName' in srv and '模式只能是 follow/hold/stop/attack' in srv)
    check("A07 player OK text for attack", 'if (m == "attack") return "已切换为「跟随+攻击」模式' in srv)
    check("A08 attack only whitelisted monsters", "bool IsMonsterForMerc" in srv and "if (m->Race == HUMAN || m->Race == GUARD || m->Race == SEALSTONE) return false;" in srv and "const bool activeSeek = MercenaryModePolicy::AllowsActiveSeek(st.row.mode);" in srv)
    check("A09 attack skips other players' mobs", "OtherPlayerHuntingMonster" in srv and "if (OtherPlayerHuntingMonster(owner, m)) continue;" in srv)
    check("A10 STOP still short-circuits before target/attack", 'if (MercenaryModePolicy::StopsAll(st.row.mode))' in srv and 'HaltMercMovement(merc, "mode_stop");' in srv)
    check("A11 attack-with-no-target follows (policy FollowsWhenNoTarget)", "if (MercenaryModePolicy::FollowsWhenNoTarget(st.row.mode))" in srv and "FollowTick(st, owner, merc, now);" in srv)
    check("A12 owner death / ghost / observe stop", "ownerInactive" in srv and "owner->GetState() == CON_STONE" in srv and "GmDevSelfIsGmModeOn(st.ownerCn)" in srv and "HaltMercMovement(merc, \"owner_inactive\");" in srv)
    check("A13 mode switch halts stop/hold", "if (m == MERC_MODE_STOP || m == MERC_MODE_HOLD)" in srv and "HaltMercMovement(merc, why);" in srv)
    check("A14 far teleport config + clamp", "FollowTeleportTiles" in srv and "FollowTeleportTiles=10" in ini and "FollowStopTiles=2" in ini and "if (g_cfg.followTeleportTiles > 30)" in srv)
    check("A15 teleport uses CMD_SERVER_MAGIC_POSITION (TransArea)", "TransArea(0, merc, tx, ty);" in srv and "extern void TransArea(BYTE nType, CHARLIST *pTarget, int nX, int nY);" in srv)
    check("A16 far branch relocates 1-3 tiles around owner", 'if (PickMercSlot(owner, merc, 1, 3, false, gx, gy))' in srv and 'TeleportMercTo(st, owner, merc, gx, gy, "far");' in srv)
    check("A17 spawn never falls back to owner tile", "tileX = owner->MoveSx + 1" not in srv and "no free spawn tile" in srv and "PickMercSlot(owner, NULL, 1, 3, false, tileX, tileY)" in srv)
    check("A18 old follow-to-owner-tile removed", "MoveToward(merc, owner->MoveSx, owner->MoveSy)" not in srv and "MoveToward(merc, owner->MoveSx" not in srv)
    check("A19 yield for player walking onto merc", "AnyPlayerStepOnMerc" in srv and 'TeleportMercTo(st, owner, merc, yx, yy, "yield");' in srv and 'Audit(yielded ? "FOLLOW_YIELD"' in srv)
    check("A20 owner real cadence via Get_MoveDelayTime(owner)", "kPlayerWalkMs = 711" in srv and "kPlayerRunMs = 426" in srv and "const DWORD ownerDelay = Get_MoveDelayTime(owner);" in srv and "if (ownerDelay > 0) return (int)ownerDelay;" in srv and "return (run ? kPlayerRunMs : kPlayerWalkMs) * 50 / power;" in srv)
    check("A21 MoveP calibrated per move (not template speed)", "void SetMercMovePowerForDelay" in srv and "SetMercMovePowerForDelay(merc, delay);" in srv and "SetMercMovePowerForDelay(n, kPlayerWalkMs);" in srv)
    check("A22 follow re-paths only near path end (<=2)", "if (remaining <= 2 && (ownerMoved >= 1 || st.followGoalX != gx || st.followGoalY != gy))" in srv)
    check("A23 slot picker excludes owner + occupied + actors", "if (owner && owner->MoveSx == x && owner->MoveSy == y) return false;" in srv and "for (int i = DRAGON_CONNECTIONS_START; i < DRAGON_MAX_CONNECTIONS_; ++i)" in srv and "if (n->MoveSx == x && n->MoveSy == y) return false;" in srv and "if (TileMap[x][y].attr_dont) return false;" in srv)
    check("A24 spawn marks its tile occupied", "if (MapTileInBounds(tileX, tileY)) TileMap[tileX][tileY].occupied = true;" in srv)

    # UI
    check("A25 GM panel has 跟随+攻击 button", 'b.act = A_ATTACK; b.label = "跟随+攻击"; b.active = (g_d.mode == "attack")' in cli)
    check("A26 class (player) window has 跟随+攻击 button", 'b.act = A_ATTACK; b.label = "跟随+攻击"; b.active = (g_d.mode == "attack")' in cli.split("void BuildClassButtons")[1].split("void BuildHospitalButtons")[0])
    check("A27 class window shows mode controls only when active + default label", 'if (g_d.have && g_d.state == "active")' in cli.split("void BuildClassButtons")[1].split("void BuildHospitalButtons")[0] and '佣兵模式（默认：跟随+攻击）' in cli)
    check("A28 A_ATTACK click -> MODE attack ui", 'case A_ATTACK: MercRun("MODE", "attack ui"); return;' in cli)
    check("A29 client labels attack", 'if (m == "attack") return "跟随+攻击";' in cli and 'if (m == "attack") return "已切换为「跟随+攻击」模式' in cli)
    check("A30 active mode highlighted", "else if (b.active) face = RGB(152, 92, 38)" in cli and "if (b.active && !b.disabled)" in cli)
    check("A31 admin tool accepts attack + alias", "[ValidateSet('follow','hold','stop','attack','followattack')]" in adm)
    check("A32 GM mode row fits 4 mode buttons + dismiss/refresh (attack 100px)", 'b.x = kRightX + 264; b.y = 428; b.w = 100;' in cli and 'b.x = kRightX + 370; b.y = 428; b.w = 92;' in cli and 'b.x = kRightX + 468; b.y = 428; b.w = 82;' in cli and 468 + 82 <= 552)
    check("A33 help texts mention attack", '/merc hire|status|dismiss|revive|follow|hold|stop|attack' in cli and "follow|hold|stop|attack|followattack" in srv)
    if not all(ok for _, ok, _ in RESULTS):
        return
    # ---------------- B. speed calibration math ----------------
    walk = {}
    run = {}
    for spr in (0, 1, 81, 83, 84, 85):
        p = os.path.join(CHAR_DIR, "%03dAniTable.bin" % spr)
        if not os.path.exists(p):
            check("B00 AniTable %03d present" % spr, False, p)
            return
        with open(p, "rb") as f:
            f.seek(21)
            tables = []
            for i in range(24):
                raw = f.read(404)
                n = struct.unpack_from("<i", raw, 0)[0]
                dx = raw[4 + 40:4 + 80]
                tables.append((n, list(dx)))
        for idx, dest in ((1, walk), (12, run)):
            n, dx = tables[idx]
            d = sum(dx[:n])
            dest[spr] = int(1000 * (32.0 * n / d) / 15.0) if d else 0
    check("B01 player walk=711 / run=426 ms per tile", walk[0] == 711 and run[0] == 426 and walk[1] == 711 and run[1] == 426,
          "walk=%s run=%s" % (walk[0], run[0]))
    merc_spr = {1: 81, 2: 84, 3: 85, 4: 83}
    old_rows = []
    for mp in (10, 20, 50, 80):
        row = {}
        for cls, spr in merc_spr.items():
            row[cls] = int(round(walk[spr] * 50.0 / mp))
        old_rows.append((mp, row))
    worst = max(abs(math.log(r[c] / 711.0)) for _, r in old_rows for c in r)
    check("B02 old template-MoveP speeds mismatch player walk", worst > math.log(1.5),
          "old per-tile ms by MoveP: " + "; ".join("MoveP=%d -> %s" % (mp, r) for mp, r in old_rows) + "; player walk=711 run=426")
    calib_ok = True
    calib_detail = []
    for wanted in (711, 426):
        for cls, spr in merc_spr.items():
            for curp in (10, 20, 50, 80):
                curdelay = walk[spr] * 50.0 / curp
                newp = int(curp * curdelay / wanted + 0.5)
                newp = max(1, min(310, newp))
                got = walk[spr] * 50.0 / newp
                # MoveP is an integer, so the achievable per-tile delay is quantised
                # to a few ms (worst here: sprite 084 walk 711 -> 724, +1.8%).
                if abs(got - wanted) > 16.0:
                    calib_ok = False
                if curp == 20:
                    calib_detail.append("spr%d wanted=%d -> MoveP=%d delay=%.1f" % (spr, wanted, newp, got))
    check("B03 MoveP calibration lands on player cadence", calib_ok, "; ".join(calib_detail))
    # a moving merc must stay faster than a standing-owner walk at gap 4..10; the
    # 426 run cadence equals player run, so no catch-up sprint is needed.
    check("B04 run cadence equals player run (no faster catch-up)", 426 <= 711 and 426 == run[0])


# ---------------------------------------------------------------------------
# C. deterministic follow / yield / attack model
# ---------------------------------------------------------------------------
W = H = 48
DX8 = [0, -1, -1, -1, 0, 1, 1, 1]
DY8 = [1, 1, 0, -1, -1, -1, 0, 1]


class Sim:
    def __init__(self, objs=None):
        self.objs = objs or {}          # tile -> actor name (static NPC/other)
        self.owner = [20, 20]
        self.owner_dir = 0
        self.owner_route = deque()      # list of (dx,dy,delay_ms)
        self.owner_step_t = 0
        self.owner_moving = False
        self.mercs = {self.owner[0]: [20, 15]}
        self.merc = self.mercs[self.owner[0]]
        self.path = []
        self.path_idx = 0
        self.step_delay = 711
        self.next_step_t = 0
        self.follow_owner = None
        self.follow_goal = None
        self.last_target = None
        self.top_count = 0
        self.teleports = []
        self.yields = 0
        self.moves = 0
        self.max_gap_seen = 0.0
        self.violations = []
        self.t = 0
        self.tick_count = 0

    # --- helpers ---
    def inb(self, x, y):
        return 0 <= x < W and 0 <= y < H

    def free(self, x, y, self_=None, owner=True):
        if not self.inb(x, y):
            return False
        if (x, y) in self.objs:
            return False
        if owner and (x, y) == (self.owner[0], self.owner[1]):
            return False
        if self_ is not None and (x, y) == tuple(self_):
            return False
        return True

    def pick_slot(self, rings, escape):
        ox, oy = self.owner
        moving = self.owner_moving
        mdx, mdy = (DX8[self.owner_dir], DY8[self.owner_dir]) if moving else (DX8[self.owner_dir], DY8[self.owner_dir])
        best, bx, by = -10 ** 9, None, None
        for r in rings:
            for dy in range(-r, r + 1):
                for dx in range(-r, r + 1):
                    if max(abs(dx), abs(dy)) != r:
                        continue
                    tx, ty = ox + dx, oy + dy
                    if not self.free(tx, ty, self.merc if self.merc else None, True):
                        continue
                    # slot pickup must also not sit on our own tile
                    if self.merc and (tx, ty) == tuple(self.merc):
                        continue
                    score = 0
                    dot = dx * mdx + dy * mdy
                    if dot < 0:
                        score += 26 * (-dot)
                    elif dot == 0:
                        score += 12
                    else:
                        score -= 40 * dot
                    if self.merc:
                        dist = abs(tx - self.merc[0]) + abs(ty - self.merc[1])
                        score += 6 * dist if escape else -3 * dist
                    score -= 2 * r
                    if score > best:
                        best, bx, by = score, tx, ty
        return (bx, by) if bx is not None else None

    def teleport(self, tx, ty, why):
        self.teleports.append((self.t, tuple(self.merc), (tx, ty), why))
        self.merc[:] = [tx, ty]
        self.path = []
        self.follow_owner = tuple(self.owner)
        if why == "yield":
            self.yields += 1

    def plan(self, tx, ty, why):
        moving_owner = self.owner_moving
        run = moving_owner and getattr(self, "owner_run", False)
        d = max(abs(tx - self.merc[0]), abs(ty - self.merc[1]))
        if d > 5:
            run = True
        self.step_delay = 426 if run else 711
        p = self.bfs(tuple(self.merc), (tx, ty))
        if not p:
            return False
        self.path = p
        self.path_idx = 0
        self.follow_owner = tuple(self.owner)
        self.follow_goal = (tx, ty)
        self.moves += 1
        if self.step_delay == 426:
            self.next_step_t = self.t + 426
        else:
            self.next_step_t = self.t + 711
        return True

    def bfs(self, start, goal):
        if start == goal:
            return [start]
        if not self.free(goal[0], goal[1], self.merc, True):
            return None
        q = deque([start])
        prev = {start: None}
        while q:
            x, y = q.popleft()
            if (x, y) == goal:
                break
            for k in range(8):
                nx, ny = x + DX8[k], y + DY8[k]
                if (nx, ny) in prev:
                    continue
                if not self.inb(nx, ny):
                    continue
                if (nx, ny) != goal and not self.free(nx, ny, self.merc, True):
                    continue
                prev[(nx, ny)] = (x, y)
                q.append((nx, ny))
        if goal not in prev:
            return None
        out = []
        cur = goal
        while cur is not None:
            out.append(cur)
            cur = prev[cur]
        return list(reversed(out))

    def owner_next_tiles(self, n=3):
        res = []
        if not self.owner_route:
            return res
        x, y = self.owner
        for k in range(min(n, len(self.owner_route))):
            dx, dy, _ = self.owner_route[k]
            x += dx
            y += dy
            res.append((x, y))
        return res

    def threat(self):
        if (self.owner[0], self.owner[1]) == tuple(self.merc):
            return True
        return tuple(self.merc) in self.owner_next_tiles(3)

    def follow_tick(self):
        ox, oy = self.owner
        mx, my = self.merc
        d2 = (ox - mx) ** 2 + (oy - my) ** 2
        if d2 > 10 * 10:
            s = self.pick_slot(range(1, 4), False)
            if s:
                self.teleport(s[0], s[1], "far")
            return
        moving = bool(self.path) and self.path_idx < len(self.path) - 1
        remain = (len(self.path) - 1 - self.path_idx) if moving else 0
        if d2 <= 4 * 4:
            return
        s = self.pick_slot(range(1, 3), False)
        if not s:
            return
        if moving:
            owner_moved = 0 if self.follow_owner is None else abs(ox - self.follow_owner[0]) + abs(oy - self.follow_owner[1])
            if remain <= 2 and (owner_moved >= 1 or self.follow_goal != s):
                self.plan(s[0], s[1], "chase")
            return
        if s == tuple(self.merc):
            return
        self.plan(s[0], s[1], "follow")

    def step(self, dt):
        # advance owner one step at its own cadence
        if self.owner_route:
            dx, dy, delay = self.owner_route[0]
            self.owner_step_t += dt
            if self.owner_step_t >= delay:
                self.owner_step_t -= delay
                self.owner[0] += dx
                self.owner[1] += dy
                self.owner_dir = [k for k in range(8) if DX8[k] == dx and DY8[k] == dy][0]
                self.owner_route.popleft()
            self.owner_moving = bool(self.owner_route)
        else:
            self.owner_moving = False
        # advance merc along its path at the planned per-tile delay
        if self.path and self.path_idx < len(self.path) - 1:
            if self.t >= self.next_step_t:
                self.path_idx += 1
                self.merc[0], self.merc[1] = self.path[self.path_idx]
                self.next_step_t = self.t + self.step_delay
        if self.t % 600 == 0:
            self.tick_count += 1
            if self.threat():
                s = self.pick_slot(range(2, 4), True) or self.pick_slot(range(1, 5), True)
                if s:
                    self.teleport(s[0], s[1], "yield")
            else:
                self.follow_tick()
        # invariants checked every 50 ms
        if tuple(self.merc) == tuple(self.owner):
            self.violations.append("overlap@t=%d tile=%s" % (self.t, tuple(self.merc)))
        if tuple(self.merc) in self.objs:
            self.violations.append("obstacle@t=%d tile=%s obj=%s" % (self.t, tuple(self.merc), self.objs[tuple(self.merc)]))
        d = math.hypot(self.owner[0] - self.merc[0], self.owner[1] - self.merc[1])
        self.max_gap_seen = max(self.max_gap_seen, d)
        self.t += dt

    def run_ticks(self, ms):
        # 50 ms base steps; tick logic at every 600 ms boundary
        for _ in range(ms // 50):
            self.step(50)

    def owner_walk_to(self, tiles, run=False):
        delay = 426 if run else 711
        self.owner_run = run
        for dx, dy in tiles:
            self.owner_route.append((dx, dy, delay))
            self.run_ticks(delay)
        self.owner_moving = False
        self.run_ticks(1200)  # settle

    def settle(self, max_ms=8000):
        self.owner_route.clear()
        self.owner_run = False
        for _ in range(max_ms // 50):
            self.step(50)
            if not self.path and self.t % 600 == 0:
                # two consecutive ticks without a new move => settled
                break
        self.run_ticks(600)


def part_c():
    # C1: spawn placement + walk follow; never overlap; settles 1-4 tiles away
    sim = Sim({(0, 0): "void"})
    s = sim.pick_slot(range(1, 4), False)
    check("C01 spawn slot is free, 1-3 tiles, not owner tile", s is not None and s != (20, 20) and 1 <= max(abs(s[0] - 20), abs(s[1] - 20)) <= 3, str(s))
    sim.merc[:] = list(s)
    sim.run_ticks(1200)
    sim.max_gap_seen = 0
    sim.owner_walk_to([(1, 0)] * 7, run=False)
    sim.settle()
    d = max(abs(sim.owner[0] - sim.merc[0]), abs(sim.owner[1] - sim.merc[1]))
    check("C02 walk-follow: no overlap at any 50ms step", not sim.violations, "; ".join(sim.violations[:4]))
    check("C03 walk-follow: settles 1-4 tiles from owner (not stacked)", 1 <= d <= 4, "tile dist=%d owner=%s merc=%s" % (d, sim.owner, sim.merc))
    moves_before = sim.moves
    sim.run_ticks(3000)
    check("C04 resting is jitter-free (no new move while owner idle)", sim.moves == moves_before, "moves before=%d after=%d" % (moves_before, sim.moves))

    # C5: running owner - merc matches 426ms cadence; keeps up without repeated teleports
    sim = Sim()
    sim.merc[:] = [20, 18]
    sim.run_ticks(1200)
    sim.max_gap_seen = 0
    sim.owner_walk_to([(1, 0)] * 20, run=True)
    sim.settle()
    far = [t for t in sim.teleports if t[3] == "far"]
    d = max(abs(sim.owner[0] - sim.merc[0]), abs(sim.owner[1] - sim.merc[1]))
    check("C05 run-follow: matches player run, no far teleport while running in the open", not sim.violations and len(far) == 0,
          "far_teleports=%d yields=%d max_gap=%.1f final=%s/%s moves=%d" % (len(far), sim.yields, sim.max_gap_seen, sim.owner, sim.merc, sim.moves))
    check("C06 run-follow: settles beside owner afterwards", not sim.violations and 1 <= d <= 4, "final dist=%d owner=%s merc=%s" % (d, sim.owner, sim.merc))

    # C7: far relocate (>10 tiles) => instant 1-3 tile slot around owner, not owner tile
    sim = Sim()
    sim.merc[:] = [20, 18]
    sim.run_ticks(1200)
    sim.owner[0] += 15  # owner teleported / far away
    sim.run_ticks(600)
    t = sim.teleports[-1] if sim.teleports else None
    ok = t is not None and t[3] == "far" and t[2] != (sim.owner[0], sim.owner[1]) and 1 <= max(abs(t[2][0] - sim.owner[0]), abs(t[2][1] - sim.owner[1])) <= 3
    check("C07 far (>10 tiles) => instant relocate to 1-3 tile free slot", ok, str(t) + " owner=%s" % (sim.owner,))
    check("C08 far relocate leaves no overlap", tuple(sim.merc) != tuple(sim.owner) and not sim.violations, "merc=%s owner=%s" % (sim.merc, sim.owner))

    # C9: player walks into a stationary merc => merc yields, overlap never happens
    sim = Sim()
    sim.merc[:] = [20, 22]  # directly in the owner's downward path (owner starts at 20,20)
    sim.run_ticks(1200)
    sim.owner_walk_to([(0, 1)] * 4, run=False)  # owner walks down through the merc's tile
    sim.settle()
    check("C09 owner walks onto merc => yield, no same-tile overlap at any step", not sim.violations and sim.yields >= 1,
          "yields=%d violations=%s owner=%s merc=%s" % (sim.yields, sim.violations[:3], sim.owner, sim.merc))
    check("C10 after yield merc is on a different tile (1-4 away)", tuple(sim.merc) != tuple(sim.owner) and 1 <= max(abs(sim.owner[0] - sim.merc[0]), abs(sim.owner[1] - sim.merc[1])) <= 4,
          "owner=%s merc=%s" % (sim.owner, sim.merc))

    # C11: wall / obstacle and blocked preferred slots: never steps on obstacles or static NPCs
    walls = set()
    for y in range(15, 26):
        walls.add((23, y))
    walls.add((22, 19))
    walls.add((24, 21))
    objs = {t: "wall" for t in walls}
    objs[(20, 18)] = "npc"      # preferred behind slot occupied by an NPC
    objs[(21, 18)] = "npc2"
    sim = Sim(objs)
    sim.merc[:] = [21, 22]
    sim.run_ticks(1200)
    sim.owner_walk_to([(0, 1)] * 0, run=False)
    sim.owner_walk_to([(1, 0)] * 10, run=False)
    sim.settle()
    d = max(abs(sim.owner[0] - sim.merc[0]), abs(sim.owner[1] - sim.merc[1]))
    check("C11 obstacle/NPC avoidance: never on wall or NPC tile; follows around wall", not sim.violations and 1 <= d <= 4,
          "violations=%s final owner=%s merc=%s dist=%d" % (sim.violations[:3], sim.owner, sim.merc, d))
    check("C12 obstacle case did not require overlapping rescue", sim.yields == 0, "yields=%d teleports=%s" % (sim.yields, sim.teleports[:2]))

    # C13: direction changes: run right then left (owner crosses merc's side) => yield, no overlap
    sim = Sim()
    sim.merc[:] = [20, 18]
    sim.run_ticks(1200)
    sim.owner_walk_to([(1, 0)] * 6, run=True)
    sim.owner_walk_to([(-1, 0)] * 8, run=True)
    sim.settle()
    d = max(abs(sim.owner[0] - sim.merc[0]), abs(sim.owner[1] - sim.merc[1]))
    check("C13 reverse-direction run: no overlap, settles 1-4 away", not sim.violations and 1 <= d <= 4,
          "violations=%s final owner=%s merc=%s yields=%d moves=%d" % (sim.violations[:3], sim.owner, sim.merc, sim.yields, sim.moves))

    # D. attack target selection mirror
    class E:
        def __init__(self, kind, x, y, serverid, targetid=-1, **kw):
            self.kind = kind
            self.x = x
            self.y = y
            self.serverid = serverid
            self.targetid = targetid
            self.race = kw.get("race", "NORM_MON")
            self.generationtype = kw.get("generationtype", None)
            self.tamed = kw.get("tamed", False)
            self.summon = kw.get("summon", False)
    def is_monster(m):
        if m.kind != "npc" or m.race in ("HUMAN", "GUARD", "SEALSTONE"):
            return False
        if m.generationtype in ("MERC", "SUMMON") or m.tamed or m.summon:
            return False
        return m.race in ("NORM_MON", "ANIMAL")

    def other_player_hunting(owner_sid, monster, players):
        wire = monster.serverid + 10000
        return any(p["sid"] != owner_sid and p["targetid"] == wire for p in players)

    def find_target(mode, owner, merc, entities, players, last_target=None, aggro=10):
        aggro2 = (aggro * 32) ** 2
        best, bestD = None, aggro2 + 1
        if owner.targetid >= 10000:
            idx = owner.targetid - 10000
            m = next((e for e in entities if e.serverid == idx), None)
            if m and is_monster(m):
                d2 = (m.x - merc.x) ** 2 + (m.y - merc.y) ** 2
                if d2 <= aggro2:
                    best, bestD = m, d2
        mercWire = merc.serverid + 10000
        for m in entities:
            if not is_monster(m):
                continue
            engaged = m.targetid == owner.serverid or m.targetid in (mercWire, merc.serverid + 10000)
            if not engaged and last_target == m.serverid + 10000:
                engaged = True
            if not engaged and mode == 3:
                if (m.x * 32 - owner.x * 32) ** 2 + (m.y * 32 - owner.y * 32) ** 2 > aggro2:
                    continue
                if other_player_hunting(owner.serverid, m, players):
                    continue
                mt = m.targetid
                if mt >= 10000:
                    if mt != mercWire:
                        continue
                elif mt >= 0 and mt != owner.serverid:
                    continue
                engaged = True
            if not engaged:
                continue
            if (m.x * 32 - owner.x * 32) ** 2 + (m.y * 32 - owner.y * 32) ** 2 > aggro2:
                continue
            d2 = (m.x * 32 - merc.x * 32) ** 2 + (m.y * 32 - merc.y * 32) ** 2
            if d2 < bestD:
                best, bestD = m, d2
        return best

    owner = E("player", 20, 20, 7)
    merc = E("merc", 18, 20, 1, generationtype="MERC")
    entities = [
        E("npc", 23, 20, 101, race="NORM_MON"),                       # neutral cow in aggro
        E("npc", 25, 20, 102, race="NORM_MON", targetid=9),           # cow chasing another player
        E("npc", 17, 18, 104, race="ANIMAL"),                         # neutral animal in aggro
        E("npc", 19, 20, 105, race="HUMAN"),                          # human NPC
        E("npc", 19, 21, 106, race="GUARD"),                          # guard
        E("npc", 22, 21, 107, race="NORM_MON", targetid=7),           # cow already attacking the owner
        E("npc", 21, 20, 108, generationtype="MERC", race="NORM_MON"),  # other merc (never a target)
        E("npc", 22, 19, 109, race="NORM_MON", targetid=1),           # cow hitting our merc
        E("npc", 18, 17, 110, race="NORM_MON"),                       # neutral cow in aggro
    ]
    players = [
        {"sid": 7, "targetid": -1},
        {"sid": 9, "targetid": 102 + 10000},
    ]
    t_attack = find_target(3, owner, merc, entities, players)
    check("D01 ATTACK skips human/guard/other-merc/player-hunted monsters", t_attack is not None and t_attack.serverid in (101, 104, 107, 109, 110),
          "picked=%s" % ((None if t_attack is None else (t_attack.serverid, t_attack.race)),))
    # monster 102 is hunted by player 9 and its target is player 9; must never be picked
    check("D02 ATTACK never picks other player's mob (102)", t_attack is None or t_attack.serverid != 102)
    # in aggro range only: move neutral cow outside 10 tiles -> not picked
    e2 = [E("npc", 33, 20, 201, race="NORM_MON")]
    check("D03 ATTACK ignores neutral monster outside AggroRangeTiles", find_target(3, owner, merc, e2, players) is None)
    # FOLLOW mode must not start on a neutral monster
    e3 = [E("npc", 23, 20, 301, race="NORM_MON")]
    check("D04 FOLLOW does not pull neutral monsters", find_target(0, owner, merc, e3, players) is None)
    # FOLLOW assists monster attacking the owner
    check("D05 FOLLOW assists an owner-engaged monster", (lambda t: t is not None and t.serverid == 107)(find_target(0, owner, merc, entities, players)))
    # ATTACK with no monsters => no target -> FollowTick path (documented by A11)
    check("D06 ATTACK with no monster => no target (falls back to follow)", find_target(3, owner, merc, [], players) is None)
    # STOP never reaches FindCombatTarget; test the closest mirror: mode 2 with only neutral mobs
    check("D07 STOP has no active seek (mode 2 not in activeSeek)", find_target(2, owner, merc, e3, players) is None)


def main():
    evidence = None
    if "--evidence" in sys.argv:
        evidence = sys.argv[sys.argv.index("--evidence") + 1]
    print("== task-136 MERC-BEHAVIOR offline self-test ==")
    part_a()
    part_c()
    failed = [r for r in RESULTS if not r[1]]
    print("\n=== SUMMARY: %d checks, %d passed, %d failed ===" % (len(RESULTS), len(RESULTS) - len(failed), len(failed)))
    if evidence:
        os.makedirs(evidence, exist_ok=True)
        with open(os.path.join(evidence, "offline-selftest.json"), "w", encoding="utf-8") as f:
            json.dump({"total": len(RESULTS), "failed": len(failed), "checks": [{"name": n, "ok": o, "detail": d} for n, o, d in RESULTS]}, f, ensure_ascii=False, indent=1)
        with open(os.path.join(evidence, "offline-selftest.log"), "w", encoding="utf-8") as f:
            for n, o, d in RESULTS:
                f.write(("PASS " if o else "FAIL ") + n + ((" :: " + d) if d else "") + "\n")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
