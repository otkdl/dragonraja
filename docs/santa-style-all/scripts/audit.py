"""Audit all 8 dirs x 6 states of gm_santa_v2 assets (READ-ONLY source)."""
import os, sys, hashlib, json
from PIL import Image, ImageDraw

SRC = sys.argv[1] if len(sys.argv) > 1 else r"D:\DragonRajaClient\data"
OUT = sys.argv[2] if len(sys.argv) > 2 else r"D:\BuildTools\santa-style-unify-assets\evidence"
os.makedirs(OUT, exist_ok=True)
STATES = ["idle", "walk", "walkB", "battle", "attack1", "attack2"]
W, H = 192, 384
BG = (84, 104, 124, 255)

def load(name):
    raw = open(os.path.join(SRC, f"gm_santa_v2_{name}.rgba"), "rb").read()
    assert len(raw) == 768 * 768 * 4, (name, len(raw))
    return Image.frombytes("RGBA", (768, 768), raw), hashlib.sha256(raw).hexdigest().upper()

def cell(im, d):
    return im.crop(((d % 4) * W, (d // 4) * H, (d % 4) * W + W, (d // 4) * H + H))

def comp(c):
    bg = Image.new("RGBA", (W, H), BG)
    bg.alpha_composite(c)
    return bg.convert("RGB")

info = {}
imgs = {}
for s in STATES:
    im, sha = load(s)
    imgs[s] = im
    info[s] = {"sha256": sha, "cells": []}
    for d in range(8):
        c = cell(im, d)
        a = c.getchannel("A")
        bb = a.getbbox()
        px = sum(1 for v in a.getdata() if v > 32)
        info[s]["cells"].append({"dir": d, "bbox": bb, "opaque_px": px,
                                 "w": bb[2]-bb[0] if bb else 0, "h": bb[3]-bb[1] if bb else 0,
                                 "cx": (bb[0]+bb[2])/2 if bb else None, "by": bb[3] if bb else None})

# full sheet: rows = states, cols = dirs, native res 192x384 + 22px header per row
CW, CH, LH = W, H, 22
sheet = Image.new("RGB", (8 * CW + 90, 6 * (CH + LH)), (24, 24, 24))
dr = ImageDraw.Draw(sheet)
for si, s in enumerate(STATES):
    for d in range(8):
        sheet.paste(comp(cell(imgs[s], d)), (90 + d * CW, si * (CH + LH) + LH))
    dr.text((4, si * (CH + LH) + 6), s, fill=(255, 255, 0))
    for d in range(8):
        dr.text((90 + d * CW + 4, si * (CH + LH) + 5), f"dir{d}", fill=(200, 220, 255))
sheet.save(os.path.join(OUT, "before_all8x6.png"))

# compact: 2x scale down? also make a 2x zoom for dir0/dir1 and for battle states
for name, dirs, states in [("before_d0_d1_all6_2x", [0, 1], STATES), ("before_action_all8_2x", list(range(8)), ["battle", "attack1", "attack2"])]:
    sub = Image.new("RGB", (len(dirs) * CW, len(states) * CH), (24, 24, 24))
    for si, s in enumerate(states):
        for di, d in enumerate(dirs):
            sub.paste(comp(cell(imgs[s], d)), (di * CW, si * CH))
    sub.resize((sub.width * 2, sub.height * 2), Image.LANCZOS).save(os.path.join(OUT, name + ".png"))

json.dump(info, open(os.path.join(OUT, "audit_before.json"), "w"), indent=1)
for s in STATES:
    print(s, info[s]["sha256"][:16])
    for c in info[s]["cells"]:
        print("  d%d bbox=%s opaque=%d" % (c["dir"], c["bbox"], c["opaque_px"]))
