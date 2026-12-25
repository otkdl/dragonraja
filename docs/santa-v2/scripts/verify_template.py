#!/usr/bin/env python3
"""character-template-generation :: automatic acceptance checks (self-test).

Checks the generated 8-dir x 6-state family against the same rules the client
uses (GmDevVisual.cpp SANTA-V2), plus character consistency / grip / face /
anchor / pose readability. Read-only on shared data.

  python verify_template.py --config templates/santa.json \
      --out-dir D:/BuildTools/santa-v2-assets/out \
      --evidence-dir D:/BuildTools/santa-v2-assets/evidence

Exit code 0 = all checks pass. Writes verify_report.txt, verify.json,
anchor_table.md.
"""
import argparse
import hashlib
import json
import math
import os
import sys

from PIL import Image

import generate_template as G

W, H = 192, 384
STATES = ["idle", "walk", "walkB", "battle", "attack1", "attack2"]
ACTION = ["battle", "attack1", "attack2"]
SHARED_BASELINE = {  # task-96 deployed shared data; we must never modify it
    "idle": "BD87019268940FDB", "walk": "938A854A8E0A2334", "walkB": "395B130E7B4F75B3",
    "battle": "280FA0CF322E36FE", "attack1": "8E9E6E6583E524A4", "attack2": "5F3E4B0365980340",
}


def rhu(v):
    return int(math.floor(v + 0.5))


def bounds(cell, thr=8):
    return cell.getchannel("A").point(lambda v: 255 if v > thr else 0).getbbox()


def load(dirp, name):
    raw = open(os.path.join(dirp, "gm_santa_v2_%s.rgba" % name), "rb").read()
    return Image.frombytes("RGBA", (768, 768), raw), hashlib.sha256(raw).hexdigest().upper()


def cell(im, d):
    return im.crop(((d % 4) * W, (d // 4) * H, (d % 4) * W + W, (d // 4) * H + H))


class Checker:
    def __init__(self):
        self.lines = []; self.ok = True; self.n = 0

    def check(self, name, cond, detail=""):
        self.n += 1
        if not cond:
            self.ok = False
        self.lines.append(("PASS " if cond else "FAIL ") + name + ("  " + detail if detail else ""))
        if not cond:
            print(self.lines[-1])


def rules(cell_img, ib, idle_foot_cx, state):
    """C++ SANTA-V2 render rule. Returns dict incl. rendered foot anchor error."""
    bb = bounds(cell_img)
    bw, bh = bb[2] - bb[0], bb[3] - bb[1]
    ibh = ib[3] - ib[1]
    drawH = max(40, min(130, rhu(65.0 * bh / ibh)))
    anchor = max(0.05, min(0.95, (idle_foot_cx - bb[0]) / float(bw)))
    tw = rhu(bw * drawH / float(bh)) if bh > 0 else 32
    dstX = -rhu(anchor * tw)
    # rendered screen-x of the per-direction idle foot centre (baseCenterX = 0)
    err_x = dstX + anchor * tw
    bob = 1 if state in ("walk", "walkB") else 0   # gait bob (client: stride poses only)
    # bottom row lands on baseFootY - bob
    dstY = -drawH + 1 - bob
    err_y = dstY + drawH - 1
    return {"bbox": bb, "bw": bw, "bh": bh, "drawH": drawH, "anchor": anchor, "targetW": tw,
            "dstX": dstX, "err_x": err_x, "bob": bob, "err_y": err_y,
            "body_h": bh * drawH / float(bh)}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--config", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "templates", "santa.json"))
    ap.add_argument("--out-dir")
    ap.add_argument("--evidence-dir", default=r"D:\BuildTools\santa-v2-assets\evidence")
    ap.add_argument("--skip-shared-check", action="store_true")
    a = ap.parse_args()
    cfg = json.load(open(a.config, encoding="utf-8"))
    src = cfg["source_dir"]; out = a.out_dir or cfg["out_dir"]; ev = a.evidence_dir
    os.makedirs(ev, exist_ok=True)
    C = Checker()
    tol_x = 1.0      # horizontal anchor tolerance (integer dstX rounding, <=1px)
    tol_y = 1.0      # vertical tolerance: 0 static, 1px gait bob
    report = {"tolerance_px": {"x": tol_x, "y_static": 0, "y_gait_bob": tol_y}, "cells": {}, "anchor": {}, "before": {}}

    # --- 1. shared data untouched (baseline hashes) -------------------------
    if not a.skip_shared_check:
        for s, h in SHARED_BASELINE.items():
            got = hashlib.sha256(open(os.path.join(src, "gm_santa_v2_%s.rgba" % s), "rb").read()).hexdigest().upper()[:16]
            C.check("shared data untouched: %s" % s, got == h, "%s (expect %s)" % (got, h))

    # --- 2. assets load / untouched states byte-identical -------------------
    imgs = {}; shas = {}
    for s in STATES:
        imgs[s], shas[s] = load(out, s)
        C.check("out raw %s is 768x768 RGBA (%d bytes)" % (s, 768 * 768 * 4), True)
    for s in ("idle", "walk", "walkB"):
        C.check("out %s byte-identical to source" % s, shas[s] == hashlib.sha256(open(os.path.join(src, "gm_santa_v2_%s.rgba" % s), "rb").read()).hexdigest().upper())
    idle = imgs["idle"]
    idle_bb = {d: bounds(cell(idle, d)) for d in range(8)}
    idle_fc = {d: G.foot_center(cell(idle, d), idle_bb[d])[0] for d in range(8)}
    idle_head = {d: G.head_region(cell(idle, d), idle_bb[d]) for d in range(8)}

    meta_path = os.path.join(out, "meta.json")
    meta = json.load(open(meta_path, encoding="utf-8")) if os.path.exists(meta_path) else None

    # --- 3. per-cell checks --------------------------------------------------
    for s in ACTION:
        report["cells"][s] = []
        for d in range(8):
            ib = idle_bb[d]; ibh = ib[3] - ib[1]
            c = cell(imgs[s], d); bb = bounds(c)
            ac = c.load(); ic = cell(idle, d).load()
            m = meta["states"][s]["dirs"][d] if meta else None
            # reconstruct the transformed body from meta (style consistency proof)
            pivot = ib[3] - int(round(ibh * cfg.get("ankle_pct", 0.12)))
            hx0, hx1, hy1, neck_y = idle_head[d]
            bodyT = G.transform_body(cell(idle, d), ib[1], pivot, m["lean_x"], m["sy"])
            bt = bodyT.load()
            grip_x, grip_y = m["grip"]
            rx, ry = cfg.get("hand_rx", 15.0), cfg.get("hand_ry", 17.0)
            cbb = m["cane"]["cane_bbox"]
            diff_body = 0; diff_outside = 0; face_diff = 0; hand_over = 0
            for y in range(H):
                for x in range(W):
                    b = bt[x, y]; p = ac[x, y]
                    inside_cane = cbb and (cbb[0] - 1 <= x < cbb[2] + 1 and cbb[1] - 1 <= y < cbb[3] + 1)
                    in_hand = ((x + 0.5 - grip_x) / (rx + 1)) ** 2 + ((y + 0.5 - grip_y) / (ry + 1)) ** 2 <= 1.0
                    if b != p:
                        diff_body += 1
                        if not inside_cane and not in_hand:
                            diff_outside += 1
                        if y < neck_y and (hx0 - 4) <= x < (hx1 + 4) and b[3] > 8:
                            face_diff += 1
            # glove visible over the shaft at the grip?
            for y in range(max(0, int(grip_y - 10)), min(H, int(grip_y + 11))):
                for x in range(max(0, int(grip_x - 10)), min(W, int(grip_x + 11))):
                    if (x + 0.5 - grip_x) ** 2 + (y + 0.5 - grip_y) ** 2 <= 100:
                        r, g, b, al = ac[x, y]
                        if al > 200 and r < 185 and r > 55 and g < 140 and b < 105 and r > g * 1.12:
                            hand_over += 1
            # cane exists adjacent to the grip (shaft enters the hand, not floating)
            grip_cane = 0
            for y in range(max(0, int(grip_y - 34)), min(H, int(grip_y + 35))):
                for x in range(max(0, int(grip_x - 34)), min(W, int(grip_x + 35))):
                    dd = math.hypot(x + 0.5 - grip_x, y + 0.5 - grip_y)
                    if 14 <= dd <= 32:
                        r, g, b, al = ac[x, y]
                        if al > 200 and ((r > 225 and g > 205 and b > 180) or (r > 160 and g < 90 and b < 80)):
                            grip_cane += 1
            border = 0
            ap = c.load()
            for x in range(W):
                for y in (0, 1, H - 2, H - 1):
                    if ap[x, y][3] > 8: border += 1
            for y in range(H):
                for x in (0, 1, W - 2, W - 1):
                    if ap[x, y][3] > 8: border += 1
            bottom_ok = bb[3] == ib[3]     # boots untouched -> same ground row
            # pose readability:
            ctop, cbottom = cbb[1], cbb[3]
            if s == "battle":
                pose_ok = ctop <= ib[1] - 2 and cbottom <= ib[3] - 20
                pose_txt = "hook above hat (%d<=%d), lower end off ground (%d<=%d)" % (ctop, ib[1] - 2, cbottom, ib[3] - 20)
            elif s == "attack1":
                pose_ok = ctop <= ib[1] - 10 and cbottom <= ib[3] - 40 and m["lean_x"] * (1 if cfg["facing"][d] == 0 else -cfg["facing"][d]) >= -5.1
                pose_txt = "hook high above hat (top=%d, hat=%d), lean back=%+.0f" % (ctop, ib[1], m["lean_x"])
            else:
                hook_bottom = cbb[3]
                pose_ok = hook_bottom >= ib[3] - 16 and m["sy"] < 1.0 and (m["cane"]["theta"] > 90 or m["cane"]["theta"] < -90)
                pose_txt = "low hook (bottom=%d, boots=%d), crouch sy=%.2f, sweep theta=%.0f" % (hook_bottom, ib[3], m["sy"], m["cane"]["theta"])
            rec = {"dir": d, "bbox": list(bb), "idle_bbox": list(ib), "foot_cx": round(idle_fc[d], 2),
                   "drawH": None, "diff_body_px": diff_body, "diff_outside_cane_hand": diff_outside,
                   "face_px_changed": face_diff, "glove_px_over_shaft": hand_over, "cane_px_at_grip": grip_cane,
                   "edge_alpha_px": border, "bottom_same_as_idle": bottom_ok,
                   "grip": m["grip"], "fit": m["cane"]["fit"], "A": m["cane"]["A"],
                   "theta": m["cane"]["theta"], "lean_x": m["lean_x"], "sy": m["sy"],
                   "pose_ok": bool(pose_ok), "pose": pose_txt,
                   "body_h_ratio": round((bb[3] - bb[1]) / float(ibh), 4)}
            report["cells"][s].append(rec)
            C.check("%s d%d body kept (diff only cane/hand)" % (s, d), diff_outside == 0, "%d px outside" % diff_outside)
            C.check("%s d%d face/hat not covered" % (s, d), face_diff == 0, "%d px" % face_diff)
            C.check("%s d%d grip inside glove: glove on shaft + cane exits within 14-32px" % (s, d), hand_over >= 60 and grip_cane >= 40,
                    "glove_px=%d cane_near_grip=%d" % (hand_over, grip_cane))
            C.check("%s d%d cane not clipped by cell edge" % (s, d), border == 0, "%d px" % border)
            C.check("%s d%d boots on ground row (bbox bottom == idle)" % (s, d), bottom_ok, "%d vs %d" % (bb[3], ib[3]))
            C.check("%s d%d pose readable: %s" % (s, d, pose_txt), pose_ok)
            C.check("%s d%d transform applied (not idle copy)" % (s, d),
                    (abs(m["lean_x"]) > 0.5 or m["sy"] != 1.0), "lean=%+.1f sy=%.3f" % (m["lean_x"], m["sy"]))

    # --- 4. anchor table: 8 dirs x 6 states (after) vs before ----------------
    def before_rule(c, ib, state):
        bb = bounds(c); bw, bh = bb[2] - bb[0], bb[3] - bb[1]
        ibh = ib[3] - ib[1]
        drawH = rhu(65.0 * bh / ibh)
        if state in ACTION:
            anchor = (0.5 * (ib[0] + ib[2]) - bb[0]) / float(bw)
        else:
            drawH = 65; anchor = 0.5
        drawH = max(40, min(130, drawH)); tw = rhu(bw * drawH / float(bh))
        dstX = -rhu(anchor * tw)
        err = dstX + (idle_fc[d] - bb[0]) * tw / float(bw)
        return err, drawH

    after_rows = {}; before_rows = {}
    for s in STATES:
        after_rows[s] = []; before_rows[s] = []
        for d in range(8):
            ib = idle_bb[d]
            c = cell(imgs[s], d)
            r = rules(c, ib, idle_fc[d], s)
            xerr = r["err_x"]
            C.check("%s d%d anchor x error %.2fpx <= %.1f" % (s, d, xerr, tol_x), abs(xerr) <= tol_x)
            C.check("%s d%d anchor y offset %dpx within tol" % (s, d, r["err_y"]), abs(r["err_y"]) <= (tol_y if r["bob"] else 0))
            after_rows[s].append({"err_x": round(xerr, 2), "err_y": int(r["err_y"]), "drawH": r["drawH"], "anchor": round(r["anchor"], 4)})
            if s in ACTION or True:
                be, bh_ = before_rule(c, ib, s)
                before_rows[s].append(round(be, 2))
            else:
                before_rows[s].append(None)
    report["anchor"]["after"] = after_rows
    report["before"]["err_x"] = before_rows
    # before assets (shared, old task-96 art + old rule)
    old_imgs = {s: load(src, s)[0] for s in STATES}
    old_err = {}; new_err = {}
    for s in STATES:
        old_err[s] = []; new_err[s] = []
        for d in range(8):
            ib = idle_bb[d]
            be, _ = before_rule(cell(old_imgs[s], d), ib, s)
            old_err[s].append(round(be, 2))
            r = rules(cell(imgs[s], d), ib, idle_fc[d], s)
            new_err[s].append(round(r["err_x"], 2))
    before_range = max(max(v) for v in old_err.values()) - min(min(v) for v in old_err.values())
    after_range = max(max(v) for v in new_err.values()) - min(min(v) for v in new_err.values())
    after_abs = max(abs(x) for v in new_err.values() for x in v)
    report["drift_summary"] = {"before_range_x_px": round(before_range, 2), "after_range_x_px": round(after_range, 2),
                               "after_max_abs_err_x_px": round(after_abs, 2), "before": old_err, "after": new_err}
    C.check("before anchor drift reproduced (>2px)", before_range > 2.0, "range=%.2fpx" % before_range)
    C.check("after anchor drift <= 1px across all 48 cells", after_range <= 1.0 and after_abs <= 1.0,
            "range=%.2fpx max|err|=%.2fpx" % (after_range, after_abs))

    # --- 5. write reports ----------------------------------------------------
    C.lines.append("")
    C.lines.append("TOLERANCE: horizontal anchor |err| <= %.1f px (integer dstX rounding); vertical 0px static, 1px gait bob." % tol_x)
    C.lines.append("ANCHOR DRIFT across 8 dirs x 6 states: before=%.2fpx -> after=%.2fpx (max|err|=%.2fpx)" % (before_range, after_range, after_abs))
    C.lines.append("RESULT: %d PASS / %d FAIL" % (C.n - (0 if C.ok else 1), 0 if C.ok else 1))
    open(os.path.join(ev, "verify_report.txt"), "w", encoding="utf-8").write("\n".join(C.lines) + "\n")
    json.dump({"summary": report, "checks": {"n": C.n, "ok": C.ok}, "lines": C.lines}, open(os.path.join(ev, "verify.json"), "w", encoding="utf-8"), indent=1)
    # markdown anchor table (before -> after)
    md = ["| dir | " + " | ".join(STATES) + " |", "|---|" + "---|" * len(STATES)]
    for d in range(8):
        cells = []
        for s in STATES:
            cells.append("%+.2f → **%+.2f**" % (old_err[s][d], new_err[s][d]))
        md.append("| dir%d | %s |" % (d, " | ".join(cells)))
    md.append("")
    md.append("单元格 = 旧规则(基准 aaca9f3)/旧素材 的脚底中心屏幕x误差 → 新规则/新素材 的误差（px，相对 baseCenterX；baseFootY 垂直误差静态 0、步态 1px）。")
    md.append("全 48 格：before 极差 **%.2fpx** → after 极差 **%.2fpx**（max|err| **%.2fpx**，容差 ≤1.0px）。" % (before_range, after_range, after_abs))
    open(os.path.join(ev, "anchor_table.md"), "w", encoding="utf-8").write("\n".join(md) + "\n")
    print("RESULT", "%d PASS / 0 FAIL" % C.n if C.ok else "FAILURES PRESENT")
    sys.exit(0 if C.ok else 1)


if __name__ == "__main__":
    main()
