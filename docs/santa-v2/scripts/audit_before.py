"""Measure current (aaca9f3) 8-dir x 6-state anchor drift and combat grip/face issues."""
import os, json, math
from PIL import Image

SRC = r"D:\DragonRajaClient\data"
W, H = 192, 384
STATES = ["idle", "walk", "walkB", "battle", "attack1", "attack2"]
HAND = [(22, 240), (150, 250), (106, 255), (36, 252), (19, 244), (155, 253), (84, 256), (41, 251)]

def load(name):
    return Image.frombytes("RGBA", (768, 768), open(os.path.join(SRC, f"gm_santa_v2_{name}.rgba"), "rb").read())

def cell(im, d):
    return im.crop(((d % 4) * W, (d // 4) * H, (d % 4) * W + W, (d // 4) * H + H))

def bounds(c, thr=8):
    return c.getchannel("A").point(lambda v: 255 if v > thr else 0).getbbox()

def foot_center(c, bb):
    a = c.getchannel("A"); px = c.load()
    # same definition as SANTA-V2: two-boot midpoint in the bottom 14% band
    band = max(8, int((bb[3] - bb[1]) * 0.14))
    xs = [x for y in range(bb[3] - band, bb[3]) for x in range(bb[0], bb[2]) if px[x, y][3] > 64]
    return 0.5 * (min(xs) + max(xs) + 1), min(xs), max(xs), band

imgs = {s: load(s) for s in STATES}
idle = imgs["idle"]
idle_bb = {d: bounds(cell(idle, d)) for d in range(8)}
idle_fc = {d: foot_center(cell(idle, d), idle_bb[d]) for d in range(8)}
print("idle bbox / foot center (cell coords):")
for d in range(8):
    bb = idle_bb[d]
    print(f" d{d}: bbox={bb} bodyCx={0.5*(bb[0]+bb[2]):.1f} footCx={idle_fc[d][0]:.1f} x[{idle_fc[d][1]},{idle_fc[d][2]}] band={idle_fc[d][3]}")

# BEFORE render rule (aaca9f3): idle/walk/walkB drawH=65 anchor=0.5;
# combat drawH=65*bboxH/idleH anchor=(idleBodyCx-bboxL)/bw
def rule_before(s, d):
    c = cell(imgs[s], d); bb = bounds(c); bw, bh = bb[2]-bb[0], bb[3]-bb[1]
    ib = idle_bb[d]; ibh = ib[3]-ib[1]
    if s in ("battle", "attack1", "attack2"):
        return bb, int(65.0*bh/ibh+0.5), (0.5*(ib[0]+ib[2])-bb[0])/bw
    return bb, 65, 0.5

def rendered(s, d):
    c = cell(imgs[s], d); bb, drawH, anchor = rule_before(s, d)
    bw, bh = bb[2]-bb[0], bb[3]-bb[1]
    drawH = max(40, min(130, drawH)); tw = int(bw*drawH/bh+0.5)
    dstX = -int(anchor*tw+0.5); dstY = -drawH+1
    # rendered screen pos of the cell foot center (idle anchor point)
    fcx = idle_fc[d][0]
    fx = dstX + (fcx - bb[0])*tw/bw
    fy = dstY + drawH - 1  # bbox bottom row -> baseFootY ; relative to baseFootY = 0
    return fx, fy, drawH, tw, anchor

print("\nBEFORE rule: rendered screen offset of per-dir IDLE foot center (baseCenterX=0, baseFootY=0):")
rows = {}
for s in STATES:
    rows[s] = {}
    xs, ys = [], []
    for d in range(8):
        fx, fy, drawH, tw, anchor = rendered(s, d)
        rows[s][d] = (fx, fy, drawH)
        xs.append(fx); ys.append(fy)
    print(f" {s:7s} x: " + " ".join(f"{x:+6.2f}" for x in xs) + f"  | range={max(xs)-min(xs):.2f}px  y range={max(ys)-min(ys):.2f}px")

# grip check for current combat art: cane bbox vs glove; face occlusion relative to idle
meta = json.load(open(r"D:\BuildTools\santa-style-unify-assets\evidence\after_meta.json"))
print("\nBEFORE combat: grip (meta grip_after) vs idle glove, face-region changed pixels vs idle:")
for s in ("battle", "attack1", "attack2"):
    out = []
    for d in range(8):
        c = cell(imgs[s], d); ic = cell(idle, d)
        ap = c.load(); ip = ic.load()
        grip = meta[s]["dirs"][d]["grip_after"]
        hx, hy = HAND[d]
        dist = math.hypot(grip[0]-hx, grip[1]-hy)
        # face region: idle opaque pixels above y=200 and within x of head
        face = 0
        for y in range(40, 200):
            for x in range(W):
                if ip[x, y][3] > 8 and ap[x, y] != ip[x, y]:
                    face += 1
        out.append((dist, face))
    print(f" {s:7s} grip-dist(px): " + " ".join(f"{o[0]:4.1f}" for o in out) + "  face-changed: " + " ".join(f"{o[1]:4d}" for o in out))

json.dump({"idle_bbox": idle_bb, "idle_foot": {d: idle_fc[d][0] for d in range(8)},
           "before_rows": {s: {d: rows[s][d] for d in range(8)} for s in STATES}},
          open(r"D:\BuildTools\santa-v2-assets\evidence\before_analysis.json", "w"), indent=1)
