"""Render after contact sheets and game-scale previews that mirror the
GmDevVisual_DrawSanta rules after SANTA-STYLE-ALL.

New rule (g_UseV2, all dirs):
  pose < 3  (idle/walk/walkB): drawH=65, anchorFrac=0.5 (unchanged from before)
  pose >= 3 (battle/attack1/attack2):
      drawH      = round(65 * bboxH / idleBboxH[dir])
      anchorFrac = (idle body bbox centre x - bbox left) / bbox width
  -> the idle body pixels render at exactly 65px and at the idle body x in every
     state/direction; only the candy cane extends the bbox and is compensated.
Benchmark also renders the OLD (before) game-scale with the pre-fix rules
(task-92: only dir0 uses idle calibration; dirs 1-7 old drawH 67/86/66 +
FootCenterFrac) so the before/after is apples-to-apples.
"""
import os, sys, math
from PIL import Image, ImageDraw

HERE = r"D:\BuildTools\santa-style-unify-assets"
EV = os.path.join(HERE, "evidence")
OUT = os.path.join(HERE, "out")
SRC = r"D:\DragonRajaClient\data"
STATES = ["idle", "walk", "walkB", "battle", "attack1", "attack2"]
W, H = 192, 384
BG = (84, 104, 124, 255)
SHADOW_BG = (38, 70, 38, 255)


def load(dirp, name):
    raw = open(os.path.join(dirp, f"gm_santa_v2_{name}.rgba"), "rb").read()
    return Image.frombytes("RGBA", (768, 768), raw)


def cell(im, d):
    return im.crop(((d % 4) * W, (d // 4) * H, (d % 4) * W + W, (d // 4) * H + H))


def bounds(c, thr=8):
    return c.getchannel("A").point(lambda v: 255 if v > thr else 0).getbbox()


def comp(c, bg=BG):
    b = Image.new("RGBA", (W, H), bg)
    b.alpha_composite(c)
    return b.convert("RGB")


def foot_center_frac(c, bb):
    a = c.getchannel("A")
    y0 = bb[1] + (bb[3] - bb[1]) * 85 // 100
    s = ws = 0.0
    px = c.load()
    for y in range(y0, bb[3]):
        for x in range(bb[0], bb[2]):
            al = px[x, y][3]
            if al > 8:
                s += al * (x + 0.5); ws += al
    if ws <= 0: return 0.5
    f = (s / ws - bb[0]) / float(bb[2] - bb[0])
    return max(0.25, min(0.75, f))


def after_sheet():
    imgs = {s: load(OUT, s) for s in STATES}
    LH = 22
    sheet = Image.new("RGB", (8 * W + 90, 6 * (H + LH)), (24, 24, 24))
    dr = ImageDraw.Draw(sheet)
    for si, s in enumerate(STATES):
        for d in range(8):
            sheet.paste(comp(cell(imgs[s], d)), (90 + d * W, si * (H + LH) + LH))
        dr.text((4, si * (H + LH) + 6), s, fill=(255, 255, 0))
        for d in range(8):
            dr.text((90 + d * W + 4, si * (H + LH) + 5), f"dir{d}", fill=(200, 220, 255))
    sheet.save(os.path.join(EV, "after_all8x6.png"))


def before_after_action():
    old = {s: load(SRC, s) for s in ("battle", "attack1", "attack2")}
    new = {s: load(OUT, s) for s in ("battle", "attack1", "attack2")}
    LH = 22
    sheet = Image.new("RGB", (8 * W, 6 * (H + LH)), (24, 24, 24))
    dr = ImageDraw.Draw(sheet)
    r = 0
    for s in ("battle", "attack1", "attack2"):
        for tag, ims in (("BEFORE", old), ("AFTER", new)):
            for d in range(8):
                sheet.paste(comp(cell(ims[s], d)), (d * W, r * (H + LH) + LH))
            dr.text((6, r * (H + LH) + 4), f"{s} {tag} - all 8 dirs (dir0-3 row0, dir4-7 row1)", fill=(255, 255, 0))
            r += 1
    sheet.save(os.path.join(EV, "before_after_action_all8.png"))


def _render_game_scaled(imgs, idle_imgs, state, d, rules):
    c = cell(imgs[state], d)
    bb = bounds(c)
    bw, bh = bb[2] - bb[0], bb[3] - bb[1]
    if rules == "after":
        if state in ("battle", "attack1", "attack2"):
            ib = bounds(cell(idle_imgs["idle"], d))
            ibh = ib[3] - ib[1]
            drawH = int(65.0 * bh / ibh + 0.5)
            anchor = (0.5 * (ib[0] + ib[2]) - bb[0]) / float(bw)
            anchor = max(0.05, min(0.95, anchor))
        else:
            drawH, anchor = 65, 0.5
    else:  # before (task-92 rules)
        if d == 0 and state in ("battle", "attack1", "attack2"):
            drawH = int(65.0 * bh / 300.0 + 0.5)
            anchor = 0.5
        elif state == "battle":
            drawH, anchor = 67, foot_center_frac(c, bb)
        elif state == "attack1":
            drawH, anchor = 86, foot_center_frac(c, bb)
        elif state == "attack2":
            drawH, anchor = 66, foot_center_frac(c, bb)
        else:
            drawH, anchor = 65, 0.5
    drawH = max(40, min(130, drawH))
    targetW = int(bw * drawH / float(bh) + 0.5) if bh > 0 else 32
    dstX = -int(anchor * targetW + 0.5)
    return c, bb, drawH, targetW, dstX, bw, bh


def game_scale(tag, dirp, rules, outname):
    imgs = {s: load(dirp, s) for s in STATES}
    idle_imgs = {"idle": load(dirp, "idle")}
    scale = 3
    cw, ch = 96, 122
    footY, baseCx = 96, 48
    sheet = Image.new("RGB", (8 * cw * scale + 74, 6 * ch * scale + 22), SHADOW_BG[:3])
    dr = ImageDraw.Draw(sheet)
    for si, s in enumerate(STATES):
        for d in range(8):
            c, bb, drawH, targetW, dstX, bw, bh = _render_game_scaled(imgs, idle_imgs, s, d, rules)
            crop = c.crop(bb).resize((targetW, drawH), Image.BILINEAR)
            tile = Image.new("RGBA", (cw, ch), SHADOW_BG)
            sh = Image.new("RGBA", (cw, ch), (0, 0, 0, 0))
            sd = ImageDraw.Draw(sh)
            rx = max(11, min(24, targetW * 3 // 5))
            sd.ellipse([baseCx - rx, footY - 3 - 5, baseCx + rx, footY - 3 + 5], fill=(12, 10, 8, 84))
            tile.alpha_composite(sh)
            tile.alpha_composite(crop, (baseCx + dstX, footY - drawH + 1))
            tile = tile.convert("RGB").resize((cw * scale, ch * scale), Image.NEAREST)
            sheet.paste(tile, (74 + d * cw * scale, 22 + si * ch * scale))
        dr.text((4, 22 + si * ch * scale + 52), s, fill=(255, 255, 0))
    for d in range(8):
        dr.text((74 + d * cw * scale + 8, 5), f"dir{d}", fill=(225, 232, 255))
    dr.text((74, 5), f"{tag}  ({rules} rules, drawH/anchor per dir)", fill=(255, 200, 120))
    sheet.save(os.path.join(EV, outname))


if __name__ == "__main__":
    after_sheet()
    before_after_action()
    game_scale("AFTER", OUT, "after", "after_game_scale_all8x6_3x.png")
    game_scale("BEFORE", SRC, "before", "before_game_scale_all8x6_3x.png")
    print("sheets done")
