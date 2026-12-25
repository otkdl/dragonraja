#!/usr/bin/env python3
"""Contact sheets + game-scale anchor previews for the character-template skill.

Renders with the SAME math as GmDevVisual_DrawSanta (v2):
  AFTER  (fix/santa-v2): drawH = round(65 * bboxH / idleBBoxH[d]) for EVERY state,
        anchorFrac = (idleFootCentreX - bboxLeft) / bboxW for EVERY state,
        footBob = 1px only on walkA/walkB stride poses (0 otherwise).
  BEFORE (aaca9f3): idle/walk/walkB drawH=65, anchor=0.5;
        combat drawH=65*bboxH/idleH, anchor=(idleBodyCentreX - bboxLeft)/bboxW.
"""
import argparse
import json
import os

from PIL import Image, ImageDraw

W, H = 192, 384
STATES = ["idle", "walk", "walkB", "battle", "attack1", "attack2"]
ACTION = ["battle", "attack1", "attack2"]
SHADOW_BG = (38, 70, 38, 255)
BG = (84, 104, 124)
SRC_DEFAULT = r"D:\DragonRajaClient\data"
OUT_DEFAULT = r"D:\BuildTools\santa-v2-assets\out"
EV_DEFAULT = r"D:\BuildTools\santa-v2-assets\evidence"
PREFIX = "gm_santa_v2_"


def load(dirp, name):
    raw = open(os.path.join(dirp, PREFIX + name + ".rgba"), "rb").read()
    return Image.frombytes("RGBA", (768, 768), raw)


def cell(im, d):
    return im.crop(((d % 4) * W, (d // 4) * H, (d % 4) * W + W, (d // 4) * H + H))


def bounds(c, thr=8):
    return c.getchannel("A").point(lambda v: 255 if v > thr else 0).getbbox()


def foot_center(c, bb, band_pct=0.14, min_band=8, alpha=64):
    px = c.load()
    band = max(min_band, int((bb[3] - bb[1]) * band_pct))
    xs = [x for y in range(max(bb[1], bb[3] - band), bb[3]) for x in range(bb[0], bb[2]) if px[x, y][3] > alpha]
    return 0.5 * (min(xs) + max(xs) + 1)


def anchor_with_metrics(c, ib, foot_cx, rules, state):
    """returns anchorFrac, drawH (before DrawScaled clamp)."""
    bb = bounds(c)
    bw, bh = bb[2] - bb[0], bb[3] - bb[1]
    ibh = ib[3] - ib[1]
    drawH = int(65.0 * bh / ibh + 0.5)
    if rules == "after":
        anchor = (foot_cx - bb[0]) / float(bw)
    else:
        if state in ACTION:
            anchor = (0.5 * (ib[0] + ib[2]) - bb[0]) / float(bw)
        else:
            drawH = 65
            anchor = 0.5
    return max(0.05, min(0.95, anchor)), max(40, min(130, drawH)), bb, bw, bh


def render_tile(c, ib, foot_cx, rules, state, d, cw=96, ch=122, footY=96, baseCx=48, scale=3,
                guide=False):
    anchor, drawH, bb, bw, bh = anchor_with_metrics(c, ib, foot_cx, rules, state)
    tw = int(bw * drawH / float(bh) + 0.5) if bh > 0 else 32
    dstX = -int(anchor * tw + 0.5)
    dstY = -drawH + 1
    tile = Image.new("RGBA", (cw, ch), SHADOW_BG)
    sh = Image.new("RGBA", (cw, ch), (0, 0, 0, 0))
    sd = ImageDraw.Draw(sh)
    # ground shadow width based on idle body width (stable, not cane-widened bbox)
    ibw = ib[2] - ib[0]
    bodyW = int(ibw * drawH / float(ib[3] - ib[1]) + 0.5)
    rx = max(11, min(24, bodyW * 3 // 5))
    sd.ellipse([baseCx - rx, footY - 3 - 5, baseCx + rx, footY - 3 + 5], fill=(12, 10, 8, 84))
    tile.alpha_composite(sh)
    crop = c.crop(bb).resize((tw, drawH), Image.LANCZOS)
    tile.alpha_composite(crop, (baseCx + dstX, footY + dstY))
    if guide:
        gd = ImageDraw.Draw(tile)
        gd.line([(baseCx, 0), (baseCx, ch)], fill=(0, 255, 255, 150), width=1)
        gd.line([(0, footY), (cw, footY)], fill=(255, 255, 0, 170), width=1)
        gd.rectangle([baseCx - 2, footY - 2, baseCx + 2, footY + 2], outline=(255, 60, 60, 255))
    return tile.convert("RGB").resize((cw * scale, ch * scale), Image.NEAREST), (anchor, drawH, tw, dstX, dstY)


def raw_sheet(assets, outname, ev, bg=BG):
    imgs = {s: load(assets, s) for s in STATES}
    LH = 22
    sheet = Image.new("RGB", (8 * W + 90, 6 * (H + LH)), (24, 24, 24))
    dr = ImageDraw.Draw(sheet)
    for si, s in enumerate(STATES):
        for d in range(8):
            c = cell(imgs[s], d)
            b = Image.new("RGBA", (W, H), bg + (255,))
            b.alpha_composite(c)
            sheet.paste(b.convert("RGB"), (90 + d * W, si * (H + LH) + LH))
        dr.text((4, si * (H + LH) + 6), s, fill=(255, 255, 0))
        for d in range(8):
            dr.text((90 + d * W + 4, si * (H + LH) + 5), "dir%d" % d, fill=(200, 220, 255))
    sheet.save(os.path.join(ev, outname))


def before_after_action(before_assets, after_assets, ev):
    old = {s: load(before_assets, s) for s in ACTION}
    new = {s: load(after_assets, s) for s in ACTION}
    LH = 22
    sheet = Image.new("RGB", (8 * W, 6 * (H + LH)), (24, 24, 24))
    dr = ImageDraw.Draw(sheet)
    r = 0
    for s in ACTION:
        for tag, ims in (("BEFORE", old), ("AFTER", new)):
            for d in range(8):
                c = cell(ims[s], d)
                b = Image.new("RGBA", (W, H), BG + (255,))
                b.alpha_composite(c)
                sheet.paste(b.convert("RGB"), (d * W, r * (H + LH) + LH))
            dr.text((6, r * (H + LH) + 4), "%s %s - all 8 dirs" % (s, tag), fill=(255, 255, 0))
            r += 1
    sheet.save(os.path.join(ev, "before_after_action_all8.png"))


def action_compare_all8(before_assets, after_assets, ev):
    """8 dirs (cols) x [before, after] (rows) for battle/attack1/attack2."""
    old = {s: load(before_assets, s) for s in ACTION}
    new = {s: load(after_assets, s) for s in ACTION}
    LH = 20
    sheet = Image.new("RGB", (8 * W, 12 * (H + LH)), (24, 24, 24))
    dr = ImageDraw.Draw(sheet)
    r = 0
    for s in ACTION:
        for tag, ims in (("BEFORE", old), ("AFTER", new)):
            for d in range(8):
                c = cell(ims[s], d)
                b = Image.new("RGBA", (W, H), BG + (255,))
                b.alpha_composite(c)
                sheet.paste(b.convert("RGB"), (d * W, r * (H + LH) + LH))
            dr.text((6, r * (H + LH) + 3), "%s %s" % (s, tag), fill=(255, 255, 0))
            r += 1
    sheet.save(os.path.join(ev, "action_before_after_8dir.png"))


def game_scale(tag, assets, rules, outname, ev, scale=3, guide=False):
    imgs = {s: load(assets, s) for s in STATES}
    idle = load(assets, "idle")
    cw, ch, footY, baseCx = 96, 122, 96, 48
    sheet = Image.new("RGB", (8 * cw * scale + 74, 6 * ch * scale + 22), SHADOW_BG[:3])
    dr = ImageDraw.Draw(sheet)
    rows = {}
    for si, s in enumerate(STATES):
        rows[s] = []
        for d in range(8):
            c = cell(imgs[s], d)
            ib = bounds(cell(idle, d))
            fc = foot_center(cell(idle, d), ib)
            tile, m = render_tile(c, ib, fc, rules, s, d, cw, ch, footY, baseCx, scale, guide=guide)
            sheet.paste(tile, (74 + d * cw * scale, 22 + si * ch * scale))
            a, dh, tw, dx, dy = m
            # rendered screen pos of idle foot centre (cell x) in tile coords
            fx = dx + (fc - bounds(c)[0]) * tw / float(bounds(c)[2] - bounds(c)[0]) - 0.5
            rows[s].append({"dir": d, "foot_x": round(fx, 2), "foot_y": 0, "drawH": dh, "anchor": round(a, 4)})
        dr.text((4, 22 + si * ch * scale + 52), s, fill=(255, 255, 0))
    for d in range(8):
        dr.text((74 + d * cw * scale + 8, 5), "dir%d" % d, fill=(225, 232, 255))
    dr.text((74, 5), "%s  (%s rules)" % (tag, rules), fill=(255, 200, 120))
    sheet.save(os.path.join(ev, outname))
    return rows


def anchor_before_after(before_assets, after_assets, ev):
    """Before/after game-scale with ground crosshair: 12 rows x 8 dirs."""
    imgs_b = {s: load(before_assets, s) for s in STATES}
    imgs_a = {s: load(after_assets, s) for s in STATES}
    idle = load(after_assets, "idle")
    scale = 2
    cw, ch, footY, baseCx = 96, 122, 96, 48
    LH = 24
    sheet = Image.new("RGB", (8 * cw * scale + 74, 12 * (ch * scale + LH) + 24), (24, 24, 24))
    dr = ImageDraw.Draw(sheet)
    dr.text((4, 4), "anchor drift: idle foot-centre rendered at baseCenterX(cyan)/baseFootY(yellow); BEFORE old rule vs AFTER new rule", fill=(255, 220, 140))
    rows = {"before": {}, "after": {}}
    r = 0
    for tag, imgs, rules in (("BEFORE", imgs_b, "before"), ("AFTER", imgs_a, "after")):
        for s in STATES:
            rows[rules][s] = []
            for d in range(8):
                c = cell(imgs[s], d)
                ib = bounds(cell(idle, d))
                fc = foot_center(cell(idle, d), ib)
                tile, m = render_tile(c, ib, fc, rules, s, d, cw, ch, footY, baseCx, scale, guide=True)
                sheet.paste(tile, (74 + d * cw * scale, 24 + r * (ch * scale + LH) + LH))
                a, dh, tw, dx, dy = m
                bb = bounds(c)
                fx = dx + (fc - bb[0]) * tw / float(bb[2] - bb[0]) - 0.5
                rows[rules][s].append(round(fx, 2))
            dr.text((4, 24 + r * (ch * scale + LH) + LH + ch * scale // 2), "%s %s" % (tag, s), fill=(255, 255, 0))
            r += 1
    for d in range(8):
        dr.text((74 + d * cw * scale + 8, 26), "dir%d" % d, fill=(225, 232, 255))
    sheet.save(os.path.join(ev, "anchor_before_after.png"))
    json.dump(rows, open(os.path.join(ev, "anchor_sheet_rows.json"), "w"), indent=1)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--before-assets", default=SRC_DEFAULT)
    ap.add_argument("--after-assets", default=OUT_DEFAULT)
    ap.add_argument("--evidence", default=EV_DEFAULT)
    a = ap.parse_args()
    os.makedirs(a.evidence, exist_ok=True)
    raw_sheet(a.after_assets, "after_all8x6.png", a.evidence)
    before_after_action(a.before_assets, a.after_assets, a.evidence)
    action_compare_all8(a.before_assets, a.after_assets, a.evidence)
    rb = game_scale("BEFORE", a.before_assets, "before", "before_game_scale_all8x6_3x.png", a.evidence)
    ra = game_scale("AFTER", a.after_assets, "after", "after_game_scale_all8x6_3x.png", a.evidence)
    anchor_before_after(a.before_assets, a.after_assets, a.evidence)
    print("sheets done")
    print("before x drift (all states):", max(max(v["foot_x"] for v in rows) - min(v["foot_x"] for v in rows) for rows in rb.values()))
    print("after  x drift (all states):", max(max(v["foot_x"] for v in rows) - min(v["foot_x"] for v in rows) for rows in ra.values()))


if __name__ == "__main__":
    main()
