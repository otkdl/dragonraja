"""Self-test for SANTA-STYLE-ALL. READ-ONLY on shared data."""
import os, sys, json, hashlib, math
from PIL import Image

HERE = r"D:\BuildTools\santa-style-unify-assets"
OUT = os.path.join(HERE, "out")
SRC = r"D:\DragonRajaClient\data"
SRC2 = r"D:\DragonRajaGM\gm-client\data"   # junction -> same files
BASE = os.path.join(HERE, "baseline")
EV = os.path.join(HERE, "evidence")
W, H = 192, 384
STATES = ["idle", "walk", "walkB", "battle", "attack1", "attack2"]
EXPECT_SHARED = {
    "idle": "BD87019268940FDB",
    "walk": "938A854A8E0A2334",
    "walkB": "395B130E7B4F75B3",
    "battle": "A3E943560A3C4F77",
    "attack1": "4A7EFC7B8D37E675",
    "attack2": "2E613ABA8CC3082B",
}
EXPECT_AFTER = {
    "battle": "280FA0CF322E36FE",
    "attack1": "8E9E6E6583E524A4",
    "attack2": "5F3E4B0365980340",
}
lines = []
def log(s):
    print(s); lines.append(s)

def sha(p):
    return hashlib.sha256(open(p, "rb").read()).hexdigest().upper()

def load(dirp, name):
    return Image.frombytes("RGBA", (768, 768), open(os.path.join(dirp, f"gm_santa_v2_{name}.rgba"), "rb").read())

def cell(im, d):
    return im.crop(((d % 4) * W, (d // 4) * H, (d % 4) * W + W, (d // 4) * H + H))

def bounds(c, thr=8):
    return c.getchannel("A").point(lambda v: 255 if v > thr else 0).getbbox()

ok = True
def check(name, cond, detail=""):
    global ok
    if not cond: ok = False
    log(("PASS " if cond else "FAIL ") + name + ("  " + detail if detail else ""))

# 1. shared data untouched
for s, h in EXPECT_SHARED.items():
    a = sha(os.path.join(SRC, f"gm_santa_v2_{s}.rgba"))[:16]
    check(f"shared untouched {s}", a == h, f"{a} vs {h}")
for s in STATES:
    a = sha(os.path.join(SRC, f"gm_santa_v2_{s}.rgba")); b = sha(os.path.join(SRC2, f"gm_santa_v2_{s}.rgba"))
    check(f"gm-client data junction same {s}", a == b)

# 2. output hashes / untouched states
for s in ("idle", "walk", "walkB"):
    check(f"out {s} byte-identical to source", sha(os.path.join(OUT, f"gm_santa_v2_{s}.rgba")) == sha(os.path.join(SRC, f"gm_santa_v2_{s}.rgba")))
for s, h in EXPECT_AFTER.items():
    got = sha(os.path.join(OUT, f"gm_santa_v2_{s}.rgba"))[:16]
    check(f"out {s} new sha", got == h, got)

# 3. per-cell body identity / cane-only diff / no clipping
meta = json.load(open(os.path.join(EV, "after_meta.json")))
idle = {s: load(OUT, s) for s in ("idle", "walk", "walkB")}
report = {}
for s in ("battle", "attack1", "attack2"):
    im = load(OUT, s)
    report[s] = []
    for d in range(8):
        ic = cell(idle["idle"], d); ac = cell(im, d)
        ip = ic.load(); ap = ac.load()
        ib = bounds(ic); ab = bounds(ac)
        changed = 0; body = 0; outside = 0; bottom_diff = 0
        cbb = meta[s]["dirs"][d]["cane_bbox"]
        for y in range(H):
            for x in range(W):
                i = ip[x, y]; a = ap[x, y]
                if i[3] > 0:
                    body += 1
                    if i != a:
                        changed += 1
                        if not (cbb[0] - 1 <= x < cbb[2] + 1 and cbb[1] - 1 <= y < cbb[3] + 1): outside += 1
                if y >= ib[3] - 20 and i != a:
                    bottom_diff += 1
        edge = 0
        for (x, y) in [(0, y) for y in range(H)] + [(1, y) for y in range(H)] + [(190, y) for y in range(H)] + [(191, y) for y in range(H)]:
            if ap[x, y][3] > 8: edge += 1
        for (x, y) in [(x, 0) for x in range(W)] + [(x, 1) for x in range(W)] + [(x, 382) for x in range(W)] + [(x, 383) for x in range(W)]:
            if ap[x, y][3] > 8: edge += 1
        rec = {"dir": d, "idle_bbox": list(ib), "action_bbox": list(ab), "cane_bbox": cbb,
               "body_px": body, "changed_px": changed, "changed_frac": round(changed / body, 4),
               "diff_outside_cane": outside, "boots_bottom20_diff": bottom_diff,
               "edge_alpha_px": edge, "bottom_same": ab[3] == ib[3]}
        report[s].append(rec)
        check(f"{s} d{d} body kept (diff only inside cane)", outside == 0 and changed / body < 0.35,
              f"changed={changed}/{body} ({changed/body:.1%}) outside={outside}")
        # boots/feet: cane must not push the body off the ground (bbox bottom must
        # stay at the idle boots bottom); boot rows may only differ where the cane
        # prop itself is drawn over them (all such pixels are inside cane_bbox).
        check(f"{s} d{d} bbox bottom == idle boots bottom (no floating)", ab[3] == ib[3], f"{ab[3]} vs {ib[3]}; boot-zone changed px={bottom_diff} (cane overlay only)")
        check(f"{s} d{d} no cell clipping", edge == 0, f"edge_px={edge}")
json.dump(report, open(os.path.join(EV, "verify_cells.json"), "w"), indent=1)

# 4. render rule math (same as GmDevVisual_DrawSanta): body height 65 & body x == idle
log("")
log("render rule check (drawH=65*bboxH/idleBboxH, anchorFrac=(idleCx-bboxX0)/bboxW):")
def round_half_up(v):
    return int(math.floor(v + 0.5))
for s in STATES:
    im = load(OUT, s)
    for d in range(8):
        ic = cell(idle["idle"], d); ib = bounds(ic)
        c = cell(im, d); b = bounds(c)
        bw, bh = b[2] - b[0], b[3] - b[1]
        ibh = ib[3] - ib[1]
        if s in ("battle", "attack1", "attack2"):
            drawH = round_half_up(65.0 * bh / ibh)
            bodyCx = 0.5 * (ib[0] + ib[2])
            anchor = (bodyCx - b[0]) / bw
            anchor = max(0.05, min(0.95, anchor))
        else:
            drawH = 65; anchor = 0.5
        drawH = max(40, min(130, drawH))
        targetW = round_half_up(bw * drawH / bh) if bh > 0 else 32
        # rendered body height = idleH/bboxH * drawH ; x offset of idle body centre = dstX + anchor*targetW (- baseCx)
        body_disp_h = ibh * drawH / bh
        body_disp_x = -round_half_up(anchor * targetW) + anchor * targetW
        if s in ("battle", "attack1", "attack2"):
            okh = abs(body_disp_h - 65.0) <= 0.7  # integer drawH rounding: <=0.5*idleH/bboxH px
            okx = abs(body_disp_x) <= 0.6
            check(f"{s} d{d} game body height=65", okh, f"h={body_disp_h:.2f}px drawH={drawH} bboxH={bh} idleH={ibh}")
            check(f"{s} d{d} game body x offset<=0.6px", okx, f"dx={body_disp_x:+.2f}px")

# 5. old (before) vs new summary for report
log("")
log("before/after: shared older states (task-92) vs new summary saved to evidence/verify_report.txt")
open(os.path.join(EV, "verify_report.txt"), "w", encoding="utf-8").write("\n".join(lines) + "\n")
print("RESULT", "ALL PASS" if ok else "FAILURES PRESENT")
sys.exit(0 if ok else 1)
