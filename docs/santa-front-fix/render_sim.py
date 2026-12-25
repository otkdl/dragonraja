"""Offscreen rendering of the front Santa frames using the EXACT runtime rules
of GmDevVisual_DrawSanta (768x768 sheet, 192x384 cells, bbox alpha>8, bilinear
DrawScaledRGBA, own ground shadow, fixed anchor). Used as before/after evidence
when no isolated in-game capture is available."""
import os, sys
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
BASE = os.path.join(HERE, "baseline")
OUT = os.path.join(HERE, "out")
EVID = os.path.join(HERE, "evidence")
os.makedirs(EVID, exist_ok=True)
SRC = r"D:\DragonRajaGM\gm-client\data"
W, H, CELLW, CELLH = 768, 768, 192, 384

def load(path):
    raw = open(path, "rb").read()
    return Image.frombytes("RGBA", (W, H), raw)

def cell_of(im, d=0):
    return im.crop(((d % 4) * CELLW, (d // 4) * CELLH, (d % 4) * CELLW + CELLW, (d // 4) * CELLH + CELLH))

def bounds(cell):
    a = cell.getchannel("A").point(lambda v: 255 if v > 8 else 0)
    bb = a.getbbox()
    return bb

def foot_center_frac(cell, bb):
    x0, y0, x1, y1 = bb; bw = x1 - x0; bh = y1 - y0
    ya = y0 + bh * 85 // 100
    px = cell.load(); s = 0.0; ws = 0.0
    for y in range(ya, y1):
        for x in range(x0, x1):
            a = px[x, y][3]
            if a > 8:
                s += a * (x + 0.5); ws += a
    if ws <= 0: return 0.5
    return min(0.75, max(0.25, (s / ws - x0) / bw))

def rgb565(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)

def unpack(c):
    return (((c >> 11) & 31) * 255 // 31, ((c >> 5) & 63) * 255 // 63, (c & 31) * 255 // 31)

def draw_shadow(buf, Wv, Hv, cx, footY, targetW):
    rx = max(11, min(24, targetW * 3 // 5)); ry = 5; cy = footY - 3
    for dy in range(-ry, ry + 1):
        y = cy + dy
        if y < 0 or y >= Hv: continue
        v = dy / ry
        for dx in range(-rx, rx + 1):
            x = cx + dx
            if x < 0 or x >= Wv: continue
            u = dx / rx; q = u * u + v * v
            if q >= 1.0: continue
            a = int(84.0 * (1.0 - q) + 0.5)
            if a <= 0: continue
            dr, dg, db = unpack(buf[y][x])
            buf[y][x] = rgb565((12 * a + dr * (255 - a)) // 255, (10 * a + dg * (255 - a)) // 255, (8 * a + db * (255 - a)) // 255)

def draw_scaled(buf, Wv, Hv, src, bb, baseCenterX, baseFootY, drawH, footBob, anchorFrac):
    """Python emulation of GmDevVisual.cpp DrawScaledRGBA (bilinear RGBA -> RGB565)."""
    b0, b1, b2, b3 = bb
    bw, bh = b2 - b0, b3 - b1
    drawH = max(40, min(130, drawH))
    targetW = int((bw * drawH) / bh + 0.5)
    dstX = baseCenterX - int(anchorFrac * targetW + 0.5)
    dstY = baseFootY - drawH + 1 - footBob
    px = src.load()
    for yy in range(drawH):
        dy = dstY + yy
        if dy < 0 or dy >= Hv: continue
        sy = b1 + (yy + 0.5) * bh / drawH - 0.5
        y0 = int(sy); fy = sy - y0
        if y0 < 0: y0 = 0; fy = 0
        y1 = min(y0 + 1, H - 1)
        for xx in range(targetW):
            dx = dstX + xx
            if dx < 0 or dx >= Wv: continue
            sx = b0 + (xx + 0.5) * bw / targetW - 0.5
            x0 = int(sx); fx = sx - x0
            if x0 < 0: x0 = 0; fx = 0
            x1 = min(x0 + 1, W - 1)
            p00 = px[x0, y0]; p10 = px[x1, y0]; p01 = px[x0, y1]; p11 = px[x1, y1]
            w00 = (1 - fx) * (1 - fy); w10 = fx * (1 - fy); w01 = (1 - fx) * fy; w11 = fx * fy
            a = int(p00[3] * w00 + p10[3] * w10 + p01[3] * w01 + p11[3] * w11 + 0.5)
            if a <= 0: continue
            a = min(255, a)
            r = int(p00[0] * w00 + p10[0] * w10 + p01[0] * w01 + p11[0] * w11 + 0.5)
            g = int(p00[1] * w00 + p10[1] * w10 + p01[1] * w01 + p11[1] * w11 + 0.5)
            bl = int(p00[2] * w00 + p10[2] * w10 + p01[2] * w01 + p11[2] * w11 + 0.5)
            dr, dg, db = unpack(buf[dy][dx])
            orr = (r * a + dr * (255 - a)) // 255
            og = (g * a + dg * (255 - a)) // 255
            ob = (bl * a + db * (255 - a)) // 255
            buf[dy][dx] = rgb565(orr, og, ob)

POSES = [("idle", "idle"), ("battle", "battle"), ("attack1", "attack1"), ("attack2", "attack2")]
# old per-pose drawH (pre-fix code) for dir 0
OLD_H = {"idle": 65, "battle": 67, "attack1": 86, "attack2": 66}

def render_sheet(base_dir, out_dir, mode):
    # mode: 'before' -> baseline sheets + old drawH/anchor; 'after' -> out sheets + new dir0 rule
    src = {}
    for pose, fname in POSES:
        p = os.path.join(out_dir if (mode == "after" and pose != "idle") else base_dir, f"gm_santa_v2_{fname}.rgba")
        src[pose] = load(p)
    Wv, Hv = 4 * 120, 140
    bg = (62, 92, 60)  # grass-like backdrop so dark outlines/cane read like in game
    rows = []
    for pose, fname in POSES:
        buf = [[rgb565(*bg) for _ in range(Wv)] for _ in range(Hv)]
        cell = cell_of(src[pose], 0)
        bb = bounds(cell)
        bh = bb[3] - bb[1]
        if mode == "after":
            drawH = int(65.0 * bh / 300.0 + 0.5) if pose != "idle" else 65
            anchor = 0.5
        else:
            drawH = OLD_H[pose]
            anchor = 0.5 if pose in ("idle", "walk", "walkB") else foot_center_frac(cell, bb)
        cx = 60  # body centre in each 120px slot
        footY = 118
        tw = int((bb[2] - bb[0]) * drawH / bh + 0.5)
        draw_shadow(buf, Wv, Hv, cx, footY, tw)
        draw_scaled(buf, Wv, Hv, cell, bb, cx, footY, drawH, 0, anchor)
        rows.append((pose, buf, drawH, anchor, bb, tw))
    return rows, Wv, Hv

def to_img(rows, Wv, Hv):
    im = Image.new("RGB", (Wv, Hv))
    px = im.load()
    for y in range(Hv):
        for x in range(Wv):
            px[x, y] = unpack(rows[y][x])
    return im

def label(img, text, color=(255, 255, 0)):
    d = ImageDraw.Draw(img); d.text((3, 2), text, fill=color)

# --- before / after strips (same 120px slots, game-scale 1:1; then 3x zoom for viewing) ---
def strip(mode, title):
    rows, Wv, Hv = render_sheet(BASE, OUT, mode)
    bg = (62, 92, 60)
    combined = [[rgb565(*bg) for _ in range(Wv)] for _ in range(Hv)]
    for i, (pose, buf, drawH, anchor, bb, tw) in enumerate(rows):
        # buf already has body at cx=60; re-render shifted to slot i*120+60
        cell = cell_of(load(os.path.join(OUT if (mode == "after" and pose != "idle") else BASE, f"gm_santa_v2_{pose}.rgba")), 0)
        drawH2 = (int(65.0 * (bb[3] - bb[1]) / 300.0 + 0.5) if pose != "idle" else 65) if mode == "after" else OLD_H[pose]
        anchor2 = 0.5 if (mode == "after" or pose == "idle") else foot_center_frac(cell, bb)
        cx = i * 120 + 60
        draw_shadow(combined, Wv, Hv, cx, 118, tw)
        draw_scaled(combined, Wv, Hv, cell, bb, cx, 118, drawH2, 0, anchor2)
    out = Image.new("RGB", (Wv, Hv + 14), (22, 22, 22))
    out.paste(to_img(combined, Wv, Hv), (0, 14))
    dr = ImageDraw.Draw(out)
    dr.text((4, 1), title, fill=(255, 255, 0))
    for i, (pose, *_rest) in enumerate(rows):
        dr.text((i * 120 + 38, Hv + 1), pose, fill=(200, 220, 255))
    return out

before = strip("before", "BEFORE (old assets + old drawH 65/67/86/66 + foot-centroid anchor)   direction 0 front")
after = strip("after", "AFTER  (idle-body front combat frames + dir0 drawH=65*bh/300 + centre anchor)  direction 0 front")
before.save(os.path.join(EVID, "before_front_game_scale.png"))
after.save(os.path.join(EVID, "after_front_game_scale.png"))
both = Image.new("RGB", (before.width, before.height * 2 + 6), (10, 10, 10))
both.paste(before, (0, 0)); both.paste(after, (0, before.height + 6))
both.resize((both.width * 3, both.height * 3), Image.NEAREST).save(os.path.join(EVID, "before_after_front_game_scale_3x.png"))
print("saved", both.size)
