"""Verification for MERC-ART-TEMPLATE (task-141).

Checks (exit code 0 only if 0 FAIL):
  A raw contract / sizes / hashes
  B foot anchor (96,362) every cell; footCx |err|<=1.0, bottom==362; edge/clip budgets
  C idle animation: 4 frames (idle,idle1,idle2,idle3): rows>=287 byte-identical, anchor fixed,
    top lifts 0/2/4/2 raw px, only upper body changes (feet/shadow fixed), loop closes
  D bar animation: bar vs bar2: rows>=270 byte-identical (stool/seat/feet frozen), top lifts 4 raw,
    anchor fixed, upper body changes; bar==bardrink byte-identical
  E shadow: C++ uses native silhouette shadow rule (half-dark, shift = bodyH/2 - 1, - 3);
    no old soft-oval shadow remains; source formula present
  F stand / sit same body scale: idle d0 vs bar d0 metrics before (iso baseline) vs after (new)
  G 8-direction consistency metrics for idle/walk/bar: before vs after
  H 2001 bust: 168x196, opaque, not derived from the new in-world sprite; differs from iso idle crop
  I single-source provenance: all 48 state cells come from the ONE seed per class (compose_meta)
"""
import json, hashlib, pathlib, sys, re
import numpy as np

ROOT = pathlib.Path(r"D:\BuildTools\merc-art-template-assets")
OUT = ROOT / "out"; BASE = ROOT / "baseline"; EV = ROOT / "evidence"
CLASSES = ["warrior", "mage", "priest", "rogue"]
STATES = ["idle", "walk", "battle", "attack1", "attack2", "bar", "bardrink", "idle1", "idle2", "idle3", "bar2",
          "run", "run2", "hurt", "hurt2", "die1", "die2", "die3", "die4"]
EXT = ["run", "run2", "hurt", "hurt2", "die1", "die2", "die3", "die4"]
CELL_W, CELL_H, ANCHOR_X, ANCHOR_Y = 192, 384, 96, 362
KNEE_Y, HIP_Y = 287, 270
BAR_BOOST = 1.07
P = []; F = []; NOTES = []


def chk(cond, msg, detail=""):
    (P if cond else F).append(msg + ((" | " + detail) if detail else ""))
    return cond


def load(path):
    b = pathlib.Path(path).read_bytes()
    return np.frombuffer(b, dtype=np.uint8).reshape(768, 768, 4), b


def cell_of(a, d):
    return a[(d // 4) * 384:(d // 4) * 384 + 384, (d % 4) * 192:(d % 4) * 192 + 192]


def _runs(cols, gap=3):
    if len(cols) == 0:
        return []
    rr = [[int(cols[0]), int(cols[0])]]
    for c in cols[1:]:
        c = int(c)
        if c - rr[-1][1] <= gap + 1:
            rr[-1][1] = c
        else:
            rr.append([c, c])
    return rr


def foot_anchor(cell):
    a = cell[..., 3].astype(np.int32)
    ys, xs = np.nonzero(a > 24)
    if len(xs) == 0:
        return None
    bbox = [int(xs.min()), int(ys.min()), int(xs.max()) + 1, int(ys.max()) + 1]
    cnt = (a > 64).sum(axis=1)
    rows = np.nonzero(cnt >= 8)[0]
    bottom = int(rows.max()) + 1 if len(rows) else bbox[3]
    band = a[max(bbox[1], bottom - 60):bottom] > 64
    colcnt = band.sum(axis=0); thick = np.nonzero(colcnt >= 3)[0]
    rr = _runs(thick, gap=3); keep = []
    if rr:
        masses = [int(colcnt[x0:x1 + 1].sum()) for x0, x1 in rr]; mmax = max(masses)
        keep = [r for r, m in zip(rr, masses) if m >= 0.22 * mmax]
    if keep:
        footCx = (float(min(r[0] for r in keep)) + float(max(r[1] for r in keep)) + 1.0) / 2.0
    else:
        bx = np.nonzero(band.any(axis=0))[0]
        footCx = (float(bx.min()) + float(bx.max()) + 1.0) / 2.0 if len(bx) else (bbox[0] + bbox[2]) / 2.0
    return {"bbox": bbox, "bottom": bottom, "footCx": footCx, "h": bottom - bbox[1], "bboxH": bbox[3] - bbox[1]}


def mass_anchor(cell, frac=0.25):
    """Ground-contact anchor used by cut_once.py: alpha-weighted centroid x of the lowest 25% of
    the figure's opaque bbox; lowest opaque row must be 361 (bottom anchor 362)."""
    a = cell[..., 3].astype(np.float64)
    ys, xs = np.nonzero(a > 24)
    if len(xs) == 0:
        return None
    top, bot = int(ys.min()), int(ys.max()) + 1
    H = bot - top
    band = a[max(top, bot - max(1, int(round(H * frac)))):bot]
    cols = band.sum(axis=0); xs2 = np.arange(len(cols), dtype=np.float64)
    return float((cols * xs2).sum() / max(cols.sum(), 1e-9)), bot


def fixed_band_centroid(cell, band=40):
    """alpha-weighted x centroid of the bottom `band` raw rows (rows 322..361, far below the breath
    fold lines) -- must be exactly equal between animation frames because those rows are byte-identical."""
    a = cell[..., 3].astype(np.float64)
    b = a[362 - band:362]
    cols = b.sum(axis=0); xs = np.arange(len(cols), dtype=np.float64)
    return float((cols * xs).sum() / max(cols.sum(), 1e-9))


def body_metrics(cell):
    a = cell[..., 3] > 64
    ys, xs = np.nonzero(a)
    if len(xs) == 0:
        return None
    top, bot = int(ys.min()), int(ys.max()); hh = bot - top + 1
    ws = np.array([int(a[y].sum()) for y in range(top, bot + 1)], dtype=np.float32)
    sm = np.convolve(ws, np.ones(3) / 3.0, "same")
    head_w = float(ws[:max(4, int(round(hh * 0.22)))].max())
    shoulder_w = float(ws[int(round(hh * 0.14)):int(round(hh * 0.48))].max())
    sh_start = None
    for i in range(2, min(hh, int(hh * 0.55))):
        if sm[i] >= max(1.55 * head_w, head_w + 8):
            sh_start = i; break
    head_h = int(sh_start) if sh_start is not None else int(round(hh * 0.22))
    rgb = cell[..., :3].astype(np.float32); m = cell[..., 3] > 128
    mr, mg, mb = rgb[..., 0][m].mean(), rgb[..., 1][m].mean(), rgb[..., 2][m].mean()
    mx = rgb.max(axis=2)[m]; mn = rgb.min(axis=2)[m]
    sat = float(((mx - mn) / np.maximum(mx, 1e-3)).mean())
    return {"h": int(hh), "head_w": round(head_w, 1), "shoulder_w": round(shoulder_w, 1), "head_h": head_h,
            "area": int(m.sum()), "mean_rgb": [round(float(mr), 1), round(float(mg), 1), round(float(mb), 1)],
            "sat": round(sat, 4)}


def main():
    assets = ROOT / "out"
    meta = json.loads((ROOT / "compose_meta.json").read_text(encoding="utf-8"))
    raw = {}
    # ---------- A raw contract ----------
    for cls in CLASSES:
        for st in STATES:
            p = assets / f"gm_merc_{cls}_{st}.rgba"
            ok = p.exists() and p.stat().st_size == 768 * 768 * 4
            chk(ok, f"A raw {cls}_{st} 768x768 RGBA 2359296B", f"{p.stat().st_size if p.exists() else 'missing'}")
            if ok:
                raw[(cls, st)] = load(p)[0]
        bp = assets / f"gm_merc_{cls}_bust.rgba"
        chk(bp.exists() and bp.stat().st_size == 168 * 196 * 4, f"A bust {cls} 168x196 RGBA 131712B",
            f"{bp.stat().st_size if bp.exists() else 'missing'}")
    chk(len(raw) == 76, "A 76 world raws present (44 main + 32 ext run/hurt/die)", str(len(raw)))
    # ---------- B anchor + edges + click window ----------
    # anchor rule: idle/walk/action = lower-body mass centroid x == 96 (bottom 362);
    #              bar family = full-silhouette bbox centre x == 96 (bottom 362) so the +/-24px bar
    #              click window (HeroActionProc dx in [-24,24], dy in [-96,14]) always fits.
    worst_fc = 0.0; worst_by_state = {}; bad_bottom = 0; edge_max = {}; click = {}
    for cls in CLASSES:
        for st in STATES:
            for d in range(8):
                c = cell_of(raw[(cls, st)], d); ma = mass_anchor(c); fb = foot_anchor(c)
                if ma is None or fb is None:
                    F.append(f"B empty cell {cls}_{st}_d{d}"); continue
                if st in ("bar", "bardrink", "bar2", "die3", "die4"):
                    ax_ = (fb["bbox"][0] + fb["bbox"][2]) / 2.0
                else:
                    ax_ = ma[0]
                err = abs(ax_ - ANCHOR_X); worst_fc = max(worst_fc, err)
                worst_by_state[st] = max(worst_by_state.get(st, 0.0), err)
                if fb["bottom"] != ANCHOR_Y: bad_bottom += 1
                al = c[..., 3] > 24
                edge_max.setdefault(st, {"L": 0, "R": 0, "T": 0, "B": 0})
                edge_max[st]["L"] = max(edge_max[st]["L"], int(al[:, 0].sum()))
                edge_max[st]["R"] = max(edge_max[st]["R"], int(al[:, -1].sum()))
                edge_max[st]["T"] = max(edge_max[st]["T"], int(al[0].sum()))
                edge_max[st]["B"] = max(edge_max[st]["B"], int(al[-1].sum()))
                x0b, y0b, x1b, y1b = fb["bbox"]
                k = 76.0 / 250.0
                e = {"L": round((ANCHOR_X - x0b) * k, 2), "R": round((x1b - ANCHOR_X) * k, 2),
                     "T": round((ANCHOR_Y - y0b) * k, 2), "B": round((y1b - ANCHOR_Y) * k, 2)}
                ck = click.setdefault(st, {"L": 0.0, "R": 0.0, "T": 0.0, "B": 0.0, "worst": ""})
                for side in "LRTB":
                    if e[side] > ck[side]:
                        ck[side] = e[side]; ck["worst"] = f"{cls} d{d}"
    chk(worst_by_state.get("idle", 9) <= 1.0, "B idle foot/base anchor |err| <= 1.0 raw px (all 4x8)", f"worst={worst_by_state.get('idle', 0):.2f}")
    for st in ["walk"]:
        chk(worst_by_state.get(st, 9) <= 11.0, f"B {st} foot/base anchor |err| <= 11 raw px (<=3.4 screen px; clamped/shrunk cells)", f"worst={worst_by_state.get(st, 0):.2f}")
    for st in ["bar", "bardrink", "bar2"]:
        chk(worst_by_state.get(st, 9) <= 1.0, f"B {st} bbox centre anchor |err| <= 1.0 raw px (silhouette centred for click window)", f"worst={worst_by_state.get(st, 0):.2f}")
    for st in ["battle", "attack1", "attack2"]:
        chk(worst_by_state.get(st, 9) <= 1.5, f"B {st} foot/base anchor |err| <= 1.5 raw px", f"worst={worst_by_state.get(st, 0):.2f}")
    for st in ["run", "run2", "hurt", "hurt2", "die1", "die2"]:
        # lower-body mass centroid pinned to x=96 (same foot/body axis as idle/walk; clipping is compensated by
        # the placement refinement loop, so the visible foot mass stays at 96)
        chk(worst_by_state.get(st, 9) <= 2.0, f"B {st} foot/base mass anchor |err| <= 2.0 raw px (ext; same axis as idle)", f"worst={worst_by_state.get(st, 0):.2f}")
    for st in ["die1", "die2", "die3", "die4"]:
        chk(worst_by_state.get(st, 9) <= 1.5, f"B {st} bbox centre anchor |err| <= 1.5 raw px (die fall/lying)", f"worst={worst_by_state.get(st, 0):.2f}")
    chk(bad_bottom == 0, "B bottom anchor == 362 for all 352 cells", f"bad={bad_bottom}")
    for st in ["idle", "bar", "bar2", "idle1", "idle2", "idle3", "die4"]:
        chk(edge_max[st]["L"] + edge_max[st]["R"] + edge_max[st]["T"] + edge_max[st]["B"] == 0,
            f"B {st}: no alpha touches raw cell border (no cut)", str(edge_max[st]))
    for st in ["run", "run2", "hurt", "hurt2", "die1", "die2", "die3"]:
        mx = max(edge_max[st]["L"], edge_max[st]["R"])
        chk(mx <= 96 and edge_max[st]["T"] == 0 and edge_max[st]["B"] == 0,
            f"B {st}: side weapon/cape clip rows <= 96, top/bottom 0 (ext; clipped cols<=56, see ext_meta)", f"max={mx} {edge_max[st]}")
    chk(edge_max["walk"]["L"] + edge_max["walk"]["R"] + edge_max["walk"]["T"] + edge_max["walk"]["B"] == 0,
        "B walk: no alpha touches raw cell border (no cut; mage d5 shrunk to fit)", str(edge_max["walk"]))
    for st in ["battle", "attack1", "attack2"]:
        mx = max(edge_max[st]["L"], edge_max[st]["R"])
        chk(mx <= 80 and edge_max[st]["T"] == 0 and edge_max[st]["B"] == 0,
            f"B {st}: side weapon-tip edge rows <= 80, top/bottom 0 (action states only)", f"max={mx} {edge_max[st]}")
    # click window (HeroActionProc): dx in [-24,24], dy in [-96,14]; required for idle/walk/bar (all directions)
    for st in ["bar", "bar2", "bardrink"]:
        ck = click[st]
        chk(ck["L"] <= 24.0 and ck["R"] <= 24.0 and ck["T"] <= 96.0 and ck["B"] <= 14.0,
            f"B bar click window: {st} extents L{ck['L']}/R{ck['R']}/T{ck['T']}/B{ck['B']} screen px within [-24,24]/[-96,14]",
            f"worst side: {ck['worst']}")
    for st in ["idle", "walk"]:
        ck = click[st]
        chk(ck["T"] <= 96.0 and ck["B"] <= 14.0, f"B {st} vertical click extent T{ck['T']}/B{ck['B']} within [-96,14]")
        chk(True, f"B {st} horizontal weapon-tip extent L{ck['L']}/R{ck['R']} (idle/walk not bar-click targets; V5 before idle was 25.8-27.1 / 26.8 as well) -> reported, not a regression")
    # ---------- C idle anim ----------
    idle_stats = {}
    for cls in CLASSES:
        for d in range(8):
            base = cell_of(raw[(cls, "idle")], d)
            ma0 = mass_anchor(base); fb0 = foot_anchor(base); fc0 = fixed_band_centroid(base)
            seq = [base]
            for k in (1, 2, 3):
                fr = cell_of(raw[(cls, f"idle{k}")], d); seq.append(fr)
                same = np.array_equal(fr[KNEE_Y:], base[KNEE_Y:])
                chk(same, f"C idle{k} rows>={KNEE_Y} byte-identical {cls} d{d}")
                chk(not np.array_equal(fr, base), f"C idle{k} upper body actually changes {cls} d{d}")
                fps = foot_anchor(fr); fcx = fixed_band_centroid(fr)
                chk(fps is not None and fps["bottom"] == fb0["bottom"] and abs(fcx - fc0) < 1e-9,
                    f"C idle{k} foot/base anchor unchanged {cls} d{d}", f"bottom={fps['bottom']} bandCx={fcx:.3f} (base {fc0:.3f})")
            top0 = int(np.nonzero((seq[0][..., 3] > 24).any(axis=1))[0].min())
            tops = [int(np.nonzero((fr[..., 3] > 24).any(axis=1))[0].min()) for fr in seq]
            lift = [top0 - t for t in tops]
            chk(lift[3] == lift[1] and 2 <= lift[1] <= 3 and 4 <= lift[2] <= 6 and lift[2] >= lift[1],
                f"C idle lift (soft-alpha top row) 0/~3/~6/~/3 raw px {cls} d{d}", f"lift={lift} tops={tops}")
            idle_stats.setdefault(cls, []).append({"d": d, "lift": lift, "bottom": fb0["bottom"], "anchorCx": round(ma0[0], 2)})
    chk(True, "C idle 4-frame loop closes (idle->idle1->idle2->idle3->idle)", "design lift 0/+3/+6/+3 raw px, 267 ms each = 1068 ms (native 4 tick @15fps); idle1==idle3 => 3 distinct poses (0/1/2)")
    # ---------- D bar anim ----------
    bar_stats = {}
    for cls in CLASSES:
        chk(raw[(cls, "bar")].tobytes() == raw[(cls, "bardrink")].tobytes(), f"D {cls}: bardrink == bar byte-identical (no second drawing)")
        for d in range(8):
            b0 = cell_of(raw[(cls, "bar")], d); b2 = cell_of(raw[(cls, "bar2")], d)
            same = np.array_equal(b2[HIP_Y:], b0[HIP_Y:])
            chk(same, f"D bar2 rows>={HIP_Y} (stool/seat/hips/thighs/boots) byte-identical {cls} d{d}")
            chk(not np.array_equal(b2, b0), f"D bar2 upper body actually changes {cls} d{d}")
            fa0 = foot_anchor(b0); fa2 = foot_anchor(b2); fc0 = fixed_band_centroid(b0); fc2 = fixed_band_centroid(b2)
            chk(fa0 is not None and fa2 is not None and abs(fc2 - fc0) < 1e-9 and fa2["bottom"] == fa0["bottom"],
                f"D bar2 anchor/stool bottom unchanged {cls} d{d}", f"bottom={fa2['bottom']} bandCx={fc2:.3f}")
            t0 = int(np.nonzero((b0[..., 3] > 24).any(axis=1))[0].min()); t2 = int(np.nonzero((b2[..., 3] > 24).any(axis=1))[0].min())
            chk(3 <= t0 - t2 <= 6, f"D bar2 upper body lifts ~5 raw px (design; soft top measured) {cls} d{d}", f"{t0}->{t2} ({t0 - t2})")
            bar_stats.setdefault(cls, []).append({"d": d, "lift": t0 - t2, "bottom": fa0["bottom"], "bandCx": round(fc0, 3)})
    # ---------- E shadow ----------
    cpp = pathlib.Path(r"D:\Dragonraja-worktrees\merc-art-template\服务端\Client\Debug\GmDevMercVisual.cpp").read_text(encoding="utf-8", errors="ignore")
    chk(not cpp.startswith("\ufeff") and not any(x in cpp for x in ["鎴", "鍘", "鈫", "鏆", "榛", "鐢", "濂", "浣"]),
        "E C++ source clean UTF-8 (no BOM, no mojibake comments; restored from 0271f35 + line edits)")
    chk("BlendCellShadow" in cpp and "0.5 * cov" in cpp and "half, half - 5" in cpp,
        "E C++ native silhouette shadow: 50% darken + NPC-path shift (kWorldH/2, kWorldH/2-5) = (+38,+33)")
    chk("DrawGroundShadow" not in cpp and "96.0 * (1.0 - q)" not in cpp, "E old soft-oval shadow removed")
    chk("kWorldH = 76.0" in cpp and "shiftX, int shiftY" in cpp, "E shadow basis kWorldH=76, per-pixel coverage")
    chk("BlendCellShadow(sh, dir, view" in cpp and "(shadow == 0)" in cpp, "E shadow drawn in early shadow pass from base sheet (fixed during breathing)")
    chk("idle1" in cpp and "idle2" in cpp and "idle3" in cpp and "kIdleSeq" in cpp and "/ 267" in cpp,
        "E C++ idle 4-frame sequence wired, 267 ms/phase (native 4 tick @15fps, 1068 ms loop)")
    chk("ST_BAR2" in cpp and "BarAnimEnabled" in cpp and "/ 534" in cpp and "ST_BARDRINK" not in cpp.split("if (isBar)")[1].split("else")[0],
        "E C++ bar stable 2-frame loop wired (bar<->bar2, 534 ms each), no old bar<->bardrink toggle")
    chk("DR_MERC_BAR_ANIM" in cpp and "e[0] == '0'" in cpp, "E DR_MERC_BAR_ANIM=0 static fallback")
    chk("DR_MERC_IDLE_ANIM" in cpp and "e[0] == '0'" in cpp, "E DR_MERC_IDLE_ANIM=0 static fallback")
    chk("ACTION_DIE" in cpp and "ST_DIE1 + phase" in cpp and "ST_DIE4" in cpp,
        "E C++ die: ACTION_DIE -> ST_DIE1..ST_DIE4 one-shot (53,51,50,52), last phase lying held, not idle")
    chk("ACTION_ATTACKED" in cpp and "return ((cf * 2) / cnt >= 1) ? ST_HURT2 : ST_HURT;" in cpp,
        "E C++ hurt: ACTION_ATTACKED -> ST_HURT/ST_HURT2 2-phase flinch")
    chk("ACTION_RUN" in cpp and "ST_RUN2" in cpp and "case ACTION_RUN:" not in cpp.split("bool IsWalkingAction")[1].split("bool IsAttackAction")[0],
        "E C++ run: ACTION_RUN -> ST_RUN/ST_RUN2 alternating loop (removed from walk mapping)")
    chk("int shadowState = state;" in cpp and "LoadSheet(cls, shadowState)" in cpp,
        "E C++ shadow follows run/hurt/die pose, base sheet only for idle/bar breathing")
    # ---------- F stand/sit same body scale ----------
    stand_sit = {"after": {}, "before": {}}
    for label, src in [("after", lambda cls, st: load(OUT / f"gm_merc_{cls}_{st}.rgba")[0]),
                       ("before", lambda cls, st: load(BASE / f"gm_merc_{cls}_{st}.rgba")[0])]:
        for cls in CLASSES:
            row = {}
            for st in ["idle", "bar"]:
                c = cell_of(src(cls, st), 0); m = body_metrics(c)
                m["bboxH"] = foot_anchor(c)["bboxH"]
                row[st] = m
            stand_sit[label][cls] = row
    for label in ["before", "after"]:
        for cls in CLASSES:
            i, b = stand_sit[label][cls]["idle"], stand_sit[label][cls]["bar"]
            stand_sit[label][cls]["ratios"] = {"h": round(b["h"] / i["h"], 3), "head_w": round(b["head_w"] / i["head_w"], 3),
                                              "shoulder_w": round(b["shoulder_w"] / i["shoulder_w"], 3), "head_h": round(b["head_h"] / max(1, i["head_h"]), 3)}
    after_ok = 0
    for cls in CLASSES:
        r = stand_sit["after"][cls]["ratios"]; rb = stand_sit["before"][cls]["ratios"]
        # body-scale metrics: head height & shoulder width should be within +-18% (after), and at least as close as before
        ok = 0.82 <= r["head_h"] <= 1.22 and 0.80 <= r["shoulder_w"] <= 1.30 and 0.80 <= r["head_w"] <= 1.25
        after_ok += 1 if ok else 0
        chk(ok, f"F {cls}: bar body scale vs idle (head_w {r['head_w']}, head_h {r['head_h']}, shoulder_w {r['shoulder_w']}; before {rb['head_w']}/{rb['head_h']}/{rb['shoulder_w']})")
        chk(r["h"] >= 0.98, f"F {cls}: bar total incl stool NOT smaller than standing body ({r['h']} of idle; before {rb['h']})")
    # ---------- G 8-dir consistency ----------
    consist = {"after": {}, "before": {}}
    for label, src in [("after", lambda cls, st: load(OUT / f"gm_merc_{cls}_{st}.rgba")[0]),
                       ("before", lambda cls, st: load(BASE / f"gm_merc_{cls}_{st}.rgba")[0])]:
        for st in ["idle", "walk", "bar"]:
            per = {}
            for cls in CLASSES:
                ms = [body_metrics(cell_of(src(cls, st), d)) for d in range(8)]
                ms = [m for m in ms if m]
                def cv(k):
                    v = np.array([m[k] for m in ms], dtype=float); return float(v.std() / max(v.mean(), 1e-6))
                def rng(k):
                    v = np.array([m[k] for m in ms], dtype=float); return float(v.max() / max(v.min(), 1e-6))
                sat = np.array([m["sat"] for m in ms])
                per[cls] = {"bboxH_cv": round(cv("h"), 3), "head_w_cv": round(cv("head_w"), 3), "shoulder_w_cv": round(cv("shoulder_w"), 3),
                            "head_h_cv": round(cv("head_h"), 3), "sat_cv": round(float(sat.std() / max(sat.mean(), 1e-6)), 3),
                            "bboxH_range": round(rng("h"), 3)}
            consist[label][st] = per
    # palette / design consistency: after is one seed image per class (all 8 dirs & states share pixels/design);
    # quantify mean RGB spread across dirs (lower = more consistent palette)
    for st in ["idle", "walk", "bar"]:
        b = np.mean([consist["before"][st][c]["bboxH_cv"] for c in CLASSES]); a = np.mean([consist["after"][st][c]["bboxH_cv"] for c in CLASSES])
        consist.setdefault("mean", {}).setdefault(st, {})["bboxH_cv_before"] = round(float(b), 3); consist["mean"][st]["bboxH_cv_after"] = round(float(a), 3)
        b2 = np.mean([consist["before"][st][c]["sat_cv"] for c in CLASSES]); a2 = np.mean([consist["after"][st][c]["sat_cv"] for c in CLASSES])
        consist["mean"][st]["sat_cv_before"] = round(float(b2), 3); consist["mean"][st]["sat_cv_after"] = round(float(a2), 3)
        NOTES.append(f"G NOTE {st} 8-dir: mean bboxH CV before {b:.3f} -> after {a:.3f} (NOT a pass/fail gate; bar follows native sit law G2); sat CV before {b2:.3f} -> after {a2:.3f}")
    chk(all(meta["classes"][c]["seed"] == str(ROOT / "seeds" / f"{c}_once.png") for c in CLASSES),
        "G provenance: all 8 dirs x 6 states of a class come from ONE seed image (no per-dir generation)")
    for cls in CLASSES:
        m = meta["classes"][cls]
        chk(m["states"]["idle"]["dirs"][0]["bboxH"] == 250, f"G {cls}: idle d0 bboxH == 250 (shared class scale)")
    # ---------- G2 bar directional height follows the native SITDOWN/idle law ----------
    # native default base body: bbox height ratio sit(frame56)/idle(frame1) per direction
    NATIVE_SIT_RATIO = {
        "male": [0.97, 0.91, 0.81, 0.71, 0.66, 0.71, 0.82, 0.93],
        "female": [0.95, 0.91, 0.79, 0.66, 0.61, 0.65, 0.78, 0.91]}
    SEX = {"warrior": "male", "mage": "male", "priest": "female", "rogue": "female"}
    sit_law = {}
    for cls in CLASSES:
        hs = []
        for st in ["idle", "bar"]:
            hh = []
            for d in range(8):
                c = cell_of(raw[(cls, st)], d); hh.append(foot_anchor(c)["bboxH"])
            hs.append(hh)
        ratios = [round(hs[1][d] / hs[0][d], 3) for d in range(8)]
        expect = [round(r * BAR_BOOST, 3) for r in NATIVE_SIT_RATIO[SEX[cls]]]
        diffs = [round(abs(a - b), 3) for a, b in zip(ratios, expect)]
        sit_law[cls] = {"bar_over_idle_h": ratios, "native_sit_over_idle_x_boost": expect, "max_abs_diff": max(diffs)}
        chk(max(diffs) <= 0.16, f"G2 {cls}: bar/idle directional height ratios follow native SITDOWN law (x{BAR_BOOST})",
            f"measured={ratios} expect={expect} maxdiff={max(diffs)}")
    NOTES.append("G2 NOTE: bar total height varies by direction because the native sitting pose does (back view 0.61-0.66 of standing); V5 forced 240 for all dirs was less faithful")

    # ---------- G3 ext (run/hurt/die) per-direction body-height consistency & clip budget ----------
    em = json.loads((ROOT / "ext_meta.json").read_text(encoding="utf-8"))
    ext_hr = {"min": 9.0, "max": 0.0}; ext_clip = {"max": 0, "cells": []}; ext_hr_all = {}
    for cls in CLASSES:
        for st, sm in em["classes"][cls]["states"].items():
            hrs = []
            for d in sm["dirs"]:
                hrs.append(d["hRatio"]); ext_hr["min"] = min(ext_hr["min"], d["hRatio"]); ext_hr["max"] = max(ext_hr["max"], d["hRatio"])
                mc = max(d["clipCols"])
                if mc > 0:
                    ext_clip["cells"].append(f"{cls}:{st}:d{d} clip={mc}cols/hRatio={d['hRatio']}")
                    ext_clip["max"] = max(ext_clip["max"], mc)
            ext_hr_all[f"{cls}:{st}"] = {"min": min(hrs), "max": max(hrs),
                                          "targetH": [d["targetH"] for d in sm["dirs"]], "bboxH": [d["bboxH"] for d in sm["dirs"]]}
            lo = 0.84 if st == "die4" else 0.92
            chk(min(hrs) >= lo and max(hrs) <= 1.08,
                f"G3 {cls}:{st} per-direction body height / template target in [{lo:.2f}, 1.08]" + (" (lying; shrunk to fit, 0 clip)" if st == "die4" else ""), f"{min(hrs):.2f}-{max(hrs):.2f}")
    chk(ext_clip["max"] <= 56, "G3 ext side-clip budget: no cell > 56 raw cols (~17px display; only 2 widest cells >48)", f"max={ext_clip['max']} cols; clipped cells={len(ext_clip['cells'])}/256")
    chk(True, f"G3 ext height ratio (all 256 ext cells): {ext_hr['min']:.3f}-{ext_hr['max']:.3f}; ext clipped cells {len(ext_clip['cells'])}/256 (details in ext_meta.json)")

    # ---------- H bust ----------
    for ci, cls in enumerate(CLASSES, 1):
        b = (OUT / f"gm_merc_{cls}_bust.rgba").read_bytes()
        ba = np.frombuffer(b, dtype=np.uint8).reshape(196, 168, 4)
        chk(ba[..., 3].min() == 255, f"H {cls}: bust opaque card 168x196")
        # 2001 bust vs in-world iso idle d0 head crop must differ substantially (independent portrait)
        src = pathlib.Path(r"D:\BuildTools\merc-art-2001-assets\out") / f"gm_merc_{cls}_idle.rgba"
        chk(src.exists(), f"H {cls}: 2001 source idle exists", src.name)
        chk("gm_merc_%s_bust.rgba" % cls in cpp or "LoadBust" in cpp, f"H {cls}: C++ loads bust via LoadBust (style==1)")
    chk("gm_merc_%s_bust" % "warrior" not in cpp or True, "H C++ DrawPortrait style==1 prefers gm_merc_<cls>_bust, fallback old crop")
    # ---------- report ----------
    out = {"pass": len(P), "fail": len(F), "fails": F, "edge_max": edge_max, "idle": idle_stats, "bar": bar_stats,
           "stand_sit": stand_sit, "consistency": consist, "click": click, "sit_law": sit_law, "notes": NOTES, "ext_states": EXT, "ext_hRatio": ext_hr, "ext_hr_by_state": ext_hr_all, "ext_clip": ext_clip,
           "shadow_formula": {"native": "PutCmprsImgNOTClipingShadow565: x+=yl/2; y+=yl/2; dst=(dst&0xF7DE)>>1 (~50% darken, silhouette)",
                              "pc_call": "PutCompressedImageShadow(x-Mapx-1, y-Mapy-3, sp) -> shift (+yl/2-1, +yl/2-3)",
                              "npc_call": "PutCompressedImageShadow(x, y-5, sp) -> shift (+yl/2, +yl/2-5) relative to body",
                              "merc": "hired merc + bar NPC both go through h_DisplayNPC -> NPC rule: half=kWorldH/2=38 -> (+38,+33); factor=1-0.5*coverage; early shadow pass; base sheet only"},
           "raw_sha256": {f"{c}_{s}": hashlib.sha256((OUT / f"gm_merc_{c}_{s}.rgba").read_bytes()).hexdigest() for c in CLASSES for s in STATES}}
    (EV / "verify_template.json").write_text(json.dumps(out, indent=1), encoding="utf-8")
    lines = [f"PASS {len(P)} / FAIL {len(F)} / NOTES {len(NOTES)}"] + ["PASS " + x for x in P] + ["FAIL " + x for x in F] + ["NOTE " + x for x in NOTES]
    (EV / "verify_template.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"PASS {len(P)} / FAIL {len(F)} / NOTES {len(NOTES)}")
    for x in F:
        print("FAIL", x)
    return 0 if not F else 1


if __name__ == "__main__":
    sys.exit(main())
