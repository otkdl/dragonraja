"""MERC-ANIM-NATIVE d0 preview: native player frames vs mercenary frames.

MVP per lead instruction: the mercenary frame = the EXACT native player frame (same
silhouette / pose / origin / tick), re-coloured with the class palette (no AI redraw,
no warp, no re-timed frames).  Thus pose/dynamics are identical by construction.

Outputs (D:\\DragonRajaGM\\docs + evidence):
  MERC-ANIM-PREVIEW-d0.png, MERC-ANIM-PREVIEW-d0.gif, MERC-ANIM-d0-<action>.gif,
  preview_metrics.json / preview_metrics.md
"""
import sys, json, pathlib
import numpy as np
from PIL import Image, ImageDraw, ImageFont

sys.stdout.reconfigure(encoding="utf-8", errors="replace")
ROOT = pathlib.Path(r"D:\BuildTools\merc-anim-native-assets")
REF = ROOT / "refs"
EVID = ROOT / "evidence"
DOCS = pathlib.Path(r"D:\DragonRajaGM\docs")
EVID.mkdir(exist_ok=True)

# ---------------------------------------------------------------------------
# Authoritative native AniTable (001000 male / 000000 female, 26 actions).
# cFrames copied verbatim from the parsed *AniTable.bin (see native_audit.json).
# ---------------------------------------------------------------------------
TICK_MS = 1000.0 / 15.0          # nCount/15.0 (char.cpp:2759) -> 66.67 ms / tick
S_RAW = {"male": 250.0 / 66, "female": 250.0 / 65}   # raw px per native px (idle 250 raw = 76 world px)
WORLD = 76.0 / 250.0

SEQ = {
    # name: (player action id, cFrames[t], loop, action label)
    "idle":          (0,  [1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 2, 2, 2, 2], True, "idle (待机)"),
    "walk":          (1,  [4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9], True, "walk (行走)"),
    "battle_walk":   (2,  [10, 10, 11, 11, 12, 12, 13, 13, 14, 14, 15, 15], True, "battle_walk (战斗行走)"),
    "run":           (12, [44, 44, 45, 45, 46, 46, 47, 47, 48, 48, 49, 49], True, "run (奔跑)"),
    "battle":        (3,  [16, 16, 16, 17, 17, 17, 18, 18, 18, 17, 17, 17], True, "battle (战斗待机)"),
    "hurt":          (13, [51, 50, 50, 50, 51, 51], False, "attacked / hurt (受击)"),
    "die_male":      (14, [53, 53, 51, 51, 51, 50, 50] + [52] * 11, False, "die (死亡, male 18t)"),
    "die_female":    (14, [24, 24, 24, 24, 51, 51, 51, 50, 50, 50, 50, 52, 52, 52], False, "die (死亡, female 14t)"),
    "attack_sword1": (4,  [19, 19, 19, 21, 22, 22, 22, 22], False, "attack_sword1 (战士大剑, action 4)"),
    "attack_bong_down": (6, [27, 27, 28, 28, 28, 29, 30, 30], False, "attack_bong_down (法/祭法杖, action 6)"),
    "attack_pensing2":  (11, [41, 41, 41, 41, 41, 42, 40, 40], False, "attack_pensing2 (盗贼双匕, action 11)"),
}

# ---------------------------------------------------------------------------
# Class palettes: 3-stop gradients (dark, mid, light) per body zone
# zones (fraction of frame bbox height): hair < .16, torso .16-.50, belt .50-.57,
# legs .57-.86, boots >= .86
# ---------------------------------------------------------------------------
SKIN = ((0x7a, 0x4a, 0x30), (0xd0, 0x96, 0x6c), (0xf6, 0xd8, 0xba))
PAL = {
    "warrior": {
        "hair":   ((0x2a, 0x1c, 0x10), (0x7a, 0x53, 0x26), (0xd8, 0xae, 0x6a)),
        "accent": ((0x3a, 0x0c, 0x0c), (0x9c, 0x22, 0x1a), (0xe8, 0x6a, 0x46)),
        "torso":  ((0x18, 0x1e, 0x28), (0x46, 0x5a, 0x70), (0xc6, 0xd4, 0xe0)),
        "belt":   ((0x30, 0x22, 0x12), (0x86, 0x62, 0x2c), (0xe6, 0xc0, 0x70)),
        "legs":   ((0x14, 0x17, 0x1d), (0x33, 0x3e, 0x4b), (0x86, 0x95, 0xa4)),
        "boots":  ((0x22, 0x16, 0x0e), (0x5a, 0x3a, 0x20), (0xc4, 0x96, 0x5a)),
    },
    "mage": {
        "hair":   ((0x4c, 0x56, 0x60), (0xa6, 0xb4, 0xc2), (0xf4, 0xf7, 0xfa)),
        "accent": ((0x2a, 0x20, 0x12), (0x76, 0x60, 0x2e), (0xe0, 0xbc, 0x70)),
        "torso":  ((0x1e, 0x24, 0x14), (0x4e, 0x5c, 0x32), (0xa8, 0xb4, 0x78)),
        "belt":   ((0x0c, 0x35, 0x3c), (0x2a, 0x9a, 0xa8), (0x9a, 0xee, 0xf4)),
        "legs":   ((0x18, 0x1c, 0x14), (0x3e, 0x48, 0x2c), (0x8c, 0x96, 0x6a)),
        "boots":  ((0x2c, 0x20, 0x12), (0x7a, 0x5a, 0x2c), (0xd2, 0xb0, 0x6c)),
    },
    "priest": {
        "hair":   ((0x2a, 0x1b, 0x10), (0x5a, 0x3a, 0x20), (0xb0, 0x80, 0x4a)),
        "accent": ((0x22, 0x30, 0x18), (0x56, 0x6c, 0x2e), (0xb8, 0xc8, 0x86)),
        "torso":  ((0x5a, 0x54, 0x3a), (0xc8, 0xbd, 0x90), (0xfa, 0xf5, 0xe0)),
        "belt":   ((0x40, 0x30, 0x12), (0x9a, 0x7c, 0x38), (0xf0, 0xd8, 0x90)),
        "legs":   ((0x3e, 0x38, 0x26), (0x9a, 0x92, 0x6c), (0xee, 0xe6, 0xc6)),
        "boots":  ((0x36, 0x28, 0x12), (0x94, 0x74, 0x3a), (0xe6, 0xc8, 0x82)),
    },
    "rogue": {
        "hair":   ((0x5c, 0x60, 0x66), (0xb8, 0xbe, 0xc6), (0xf7, 0xf9, 0xfc)),
        "accent": ((0x40, 0x16, 0x06), (0xa8, 0x46, 0x12), (0xf0, 0x98, 0x50)),
        "torso":  ((0x10, 0x0d, 0x0b), (0x33, 0x2b, 0x26), (0x96, 0x84, 0x70)),
        "belt":   ((0x0a, 0x08, 0x07), (0x2c, 0x25, 0x20), (0x7a, 0x68, 0x54)),
        "legs":   ((0x0c, 0x0b, 0x0b), (0x2c, 0x26, 0x22), (0x7a, 0x6c, 0x5c)),
        "boots":  ((0x14, 0x0e, 0x0a), (0x45, 0x30, 0x1f), (0xb0, 0x76, 0x3c)),
    },
}


def zone_for(z):
    if z < 0.105:
        return "hair"
    if z < 0.20:
        return "skin"
    if z < 0.31:
        return "accent"
    if z < 0.50:
        return "torso"
    if z < 0.575:
        return "belt"
    if z < 0.86:
        return "legs"
    return "boots"


def lerp3(stops, t):
    t = max(0.0, min(1.0, t))
    if t < 0.5:
        u = t / 0.5
        a, b = stops[0], stops[1]
    else:
        u = (t - 0.5) / 0.5
        a, b = stops[1], stops[2]
    return tuple(int(round(a[i] + (b[i] - a[i]) * u)) for i in range(3))


def colorize(rgba, cls):
    """Map the native grayscale body to the class palette, preserving alpha & shading."""
    arr = rgba.astype(np.float32)
    a = arr[:, :, 3]
    ys, xs = np.where(a > 0)
    if len(xs) == 0:
        return rgba.copy()
    top, bot = int(ys.min()), int(ys.max())
    H = max(1, bot - top + 1)
    lum = (0.299 * arr[:, :, 0] + 0.587 * arr[:, :, 1] + 0.114 * arr[:, :, 2])
    vals = lum[a > 0]
    lo, hi = np.percentile(vals, 4), np.percentile(vals, 96)
    out = np.zeros_like(rgba)
    pal = PAL[cls]
    for y in range(top, bot + 1):
        z = (y - top) / H
        zn = zone_for(z)
        stops = SKIN if zn == "skin" else pal[zn]
        row = arr[y]
        idx = np.where(row[:, 3] > 0)[0]
        for x in idx:
            t = (lum[y, x] - lo) / max(1.0, hi - lo)
            # keep some native warm chroma lightly
            c = lerp3(stops, t)
            out[y, x, 0] = c[0]
            out[y, x, 1] = c[1]
            out[y, x, 2] = c[2]
            out[y, x, 3] = row[x, 3]
    return out


# ---------------------------------------------------------------------------
def load_native(sex, j, d=0):
    return np.array(Image.open(REF / f"native_{sex}_d{d}_j{j}.png").convert("RGBA"))


def native_meta(sex, d, j):
    m = json.loads((REF / "native_frames_meta.json").read_text(encoding="utf-8"))
    return m[sex]["dirs"][str(d)][str(j)]


def paste_anchored(canvas, rgba, ox, oy, ax, ay, scale, colorize_cls=None):
    im = Image.fromarray(rgba if colorize_cls is None else colorize(rgba, colorize_cls), "RGBA")
    nw = max(1, int(round(im.width * scale)))
    nh = max(1, int(round(im.height * scale)))
    big = im.resize((nw, nh), Image.LANCZOS)
    px = int(round(ax - ox * scale))
    py = int(round(ay - oy * scale))
    canvas.alpha_composite(big, (px, py))
    return px, py, nw, nh


def draw_foot_metrics(sex, cls, frames, action):
    """Measure per-frame foot anchor in raw space (anchor maps to raw (192, ...))."""
    S = S_RAW[sex]
    rows = []
    for j in frames:
        rgba = load_native(sex, j, 0)
        meta = native_meta(sex, 0, j)
        ox, oy, w, h = meta["ox"], meta["oy"], meta["w"], meta["h"]
        a = rgba[:, :, 3] > 0
        ys, xs = np.where(a)
        bottom = int(ys.max())
        top = int(ys.min())
        bh = bottom - top + 1
        band_top = bottom - max(2, int(round(bh * 0.12))) + 1
        band = a[band_top:bottom + 1]
        by, bx = np.where(band)
        foot_cx = (bx.min() + bx.max() + 1) / 2.0
        # anchored coords: relative to native origin (ox, oy)
        rows.append({
            "j": j,
            "ox": ox, "oy": oy,
            "footCxRelNative": round(float(foot_cx - ox), 3),
            "footCxRelRaw": round(float((foot_cx - ox) * S), 2),
            "footCxRelWorld": round(float((foot_cx - ox) * S * WORLD), 2),
            "bottomRelNative": int(bottom - oy),
            "bottomRelRaw": round(float((bottom - oy) * S), 2),
            "bottomRelWorld": round(float((bottom - oy) * S * WORLD), 2),
            "bottomRawAbs": round(362.0 + (bottom - oy) * S, 2),
            "heightRaw": round(float(bh * S), 2),
        })
    return rows


def summarize(rows, label):
    b = [r["bottomRawAbs"] for r in rows]
    f = [r["footCxRelRaw"] for r in rows]
    bb = [r["bottomRelRaw"] for r in rows]
    return {
        "action": label,
        "frames": [r["j"] for r in rows],
        "footCxRelRaw": f,
        "bottomRelRaw": bb,
        "bottomRawAbs": b,
        "footCxSpreadRaw": round(max(f) - min(f), 2),
        "bottomSpreadRaw": round(max(b) - min(b), 2),
        "footCxSpreadWorldPx": round((max(f) - min(f)) * WORLD, 2),
        "bottomSpreadWorldPx": round((max(b) - min(b)) * WORLD, 2),
        "perFrame": rows,
    }


def font(sz, cjk=False):
    paths = ([r"C:\Windows\Fonts\msyh.ttc", r"C:\Windows\Fonts\msyhbd.ttc"] if cjk else
             [r"C:\Windows\Fonts\consola.ttf", r"C:\Windows\Fonts\arial.ttf"])
    for p in paths:
        try:
            return ImageFont.truetype(p, sz)
        except Exception:
            pass
    return ImageFont.load_default()


# ---------------------------------------------------------------------------
# Preview scene for the d0 Rogue (female) showcase
# ---------------------------------------------------------------------------
SHOW = {
    "class": "rogue", "sex": "female", "title": "Rogue 盗贼 · female base (000000.spr / 000AniTable.bin) · d0 front",
    "actions": [
        ("idle", "idle"),
        ("walk", "walk"),
        ("run", "run"),
        ("battle", "battle"),
        ("attack", "attack_pensing2"),
        ("hurt", "hurt"),
        ("die", "die_female"),
    ],
}

SCALE_PREV = 2.0          # 2x native px  (world = 1.169x native px -> preview = 1.71x world)
CELL_W, CELL_H, BASE_Y = 132, 190, 150
AX = 66
GUT = 108
PAD = 14


def build_contact():
    cls, sex = SHOW["class"], SHOW["sex"]
    f_title = font(24, True)
    f_hdr = font(15, True)
    f_sub = font(13)
    f_cell = font(11)
    f_small = font(10)

    maxcols = max(len(SEQ[k][1]) for _, k in SHOW["actions"])
    W = GUT + maxcols * CELL_W + PAD
    act_h = 28 + 2 * CELL_H + 10
    header_h = 116
    H = header_h + len(SHOW["actions"]) * act_h + 30
    img = Image.new("RGBA", (W, H), (22, 24, 28, 255))
    d = ImageDraw.Draw(img)

    # header
    d.text((PAD, 10), "MERC-ANIM-NATIVE · 原生玩家动作帧 → 佣兵逐帧一致（姿态/节奏/脚底）", font=f_title, fill=(255, 236, 170))
    d.text((PAD, 44), "MVP: mercenary frame = the SAME native player base-body frame (identical silhouette/pose/origin/tick) + class palette; no warp, no redraw, no re-timing. Weapons/outfit overlay = next phase.", font=f_sub, fill=(215, 220, 228))
    d.text((PAD, 63), f"SHOWCASE: {SHOW['title']}   |   tick = 66.67 ms @15 fps (AniTable nCount/15; char.cpp:2759)   |   preview scale 2.0x native px; merc world height 76 px (kWorldH, kept)", font=f_sub, fill=(215, 220, 228))
    d.text((PAD, 82), "ROWS:  PC native = original game sprite   |   MERC = recoloured same frame, yellow outline = native silhouette edge (identical -> outline hugs merc exactly)", font=f_sub, fill=(190, 200, 212))
    d.text((PAD, 100), "Cyan line = native sprite origin (ox,oy) = ground/foot point (same anchor every frame). Frame numbers j are 1-based SPR indices (cFrame). t = tick index, ms = t*66.67.", font=f_sub, fill=(150, 160, 172))

    y = header_h
    metrics = {}
    for name, key in SHOW["actions"]:
        aid, frames, loop, label = SEQ[key]
        ticks = len(frames)
        dur = ticks * TICK_MS
        rows = draw_foot_metrics(sex, cls, frames, name)
        summ = summarize(rows, name)
        metrics[name] = summ
        # unique-frame metrics table (for the report)
        uniq = []
        seen = set()
        for r in rows:
            if r["j"] not in seen:
                seen.add(r["j"])
                uniq.append(r)
        # action header
        d.rectangle((0, y, W, y + 26), fill=(34, 38, 46, 255))
        cf = ",".join(str(x) for x in frames)
        head = f"{label}   |   action {aid}   nCount={ticks}   cFrames=[{cf}]   {ticks} ticks x 66.67ms = {dur:.0f}ms   {'LOOP' if loop else 'ONCE'}"
        d.text((PAD, y + 5), head, font=f_hdr, fill=(255, 236, 170))
        foot_txt = (f"foot: bottom Δ={summ['bottomSpreadWorldPx']:.2f}px(world) / {summ['bottomSpreadRaw']:.1f}raw   "
                    f"footCx Δ={summ['footCxSpreadWorldPx']:.2f}px(world) / {summ['footCxSpreadRaw']:.1f}raw")
        d.text((W - 520, y + 7), foot_txt, font=f_sub, fill=(130, 235, 210))
        y += 28

        for ri, kind in enumerate(("pc", "merc")):
            ry = y + ri * CELL_H
            # gutter label
            d.text((PAD, ry + BASE_Y - 8), "PC native" if kind == "pc" else "MERC (MVP)", font=f_hdr,
                   fill=(150, 200, 255) if kind == "pc" else (255, 190, 120))
            # baseline
            d.line((GUT, ry + BASE_Y, GUT + ticks * CELL_W, ry + BASE_Y), fill=(90, 190, 200, 255), width=1)
            for t, j in enumerate(frames):
                cx = GUT + t * CELL_W
                rgba = load_native(sex, j, 0)
                meta = native_meta(sex, 0, j)
                ox, oy = meta["ox"], meta["oy"]
                cell = Image.new("RGBA", (CELL_W, CELL_H), (0, 0, 0, 0))
                paste_anchored(cell, rgba, ox, oy, AX, BASE_Y, SCALE_PREV, None if kind == "pc" else cls)
                if kind == "merc":
                    # native silhouette edge in yellow (proves merc == native pose pixel-for-pixel)
                    na = np.array(Image.fromarray(rgba, "RGBA").resize((int(round(rgba.shape[1] * SCALE_PREV)), int(round(rgba.shape[0] * SCALE_PREV))), Image.LANCZOS))
                    m = na[:, :, 3] > 96
                    px = int(round(AX - ox * SCALE_PREV)); py = int(round(BASE_Y - oy * SCALE_PREV))
                    ca = np.array(cell)
                    Hc, Wc = ca.shape[:2]
                    mm = np.zeros((Hc, Wc), dtype=bool)
                    x0, y0 = max(0, px), max(0, py)
                    x1, y1 = min(Wc, px + m.shape[1]), min(Hc, py + m.shape[0])
                    if x1 > x0 and y1 > y0:
                        mm[y0:y1, x0:x1] = m[y0 - py:y1 - py, x0 - px:x1 - px]
                    er = mm.copy()
                    er[1:, :] &= mm[:-1, :]; er[:-1, :] &= mm[1:, :]
                    er[:, 1:] &= mm[:, :-1]; er[:, :-1] &= mm[:, 1:]
                    edge = mm & ~er
                    ca[edge] = (255, 226, 70, 150)
                    cell = Image.fromarray(ca, "RGBA")
                img.alpha_composite(cell, (cx, ry))
                # labels
                lx = cx + 4
                d.text((lx, ry + 2), f"t{t} · {t * TICK_MS:.0f}ms", font=f_cell, fill=(200, 205, 215))
                d.text((lx, ry + 15), f"j{j}", font=f_cell, fill=(255, 236, 150))
                if t > 0 and frames[t] == frames[t - 1]:
                    d.text((lx, ry + 28), "same pose", font=f_small, fill=(120, 126, 136))
            # column separators (faint)
            for t in range(1, ticks):
                d.line((GUT + t * CELL_W, ry, GUT + t * CELL_W, ry + CELL_H), fill=(36, 40, 46, 255), width=1)
        y += 2 * CELL_H + 8

    # footer
    d.text((PAD, H - 24), "Generated by scripts/build_preview.py from D:\\DragonRajaClient\\char\\000AniTable.bin + 000000.spr (read-only). Evidence: evidence/preview_metrics.json", font=f_small, fill=(140, 146, 156))
    out = DOCS / "MERC-ANIM-PREVIEW-d0.png"
    img.convert("RGB").save(out)
    (EVID / "preview_metrics.json").write_text(json.dumps(metrics, ensure_ascii=False, indent=1), encoding="utf-8")
    print("saved", out, img.size)
    return metrics


# ---------------------------------------------------------------------------
# GIFs
# ---------------------------------------------------------------------------
def render_gif_frame(cls, sex, action_name, key, t, j, frames):
    aid, frs, loop, label = SEQ[key]
    CW, CH, BY = 132, 176, 138
    hdr = 26
    W = 92 + 2 * CW + 16 + 12
    H = hdr + CH + 24
    img = Image.new("RGBA", (W, H), (22, 24, 28, 255))
    d = ImageDraw.Draw(img)
    fh = font(14, True); fs = font(12); fsm = font(10)
    d.text((8, 5), f"{label}   t{t} / {len(frs)}   j{j}   {t * TICK_MS:.0f}ms   ({'LOOP' if loop else 'ONCE'})", font=fh, fill=(255, 236, 170))
    d.text((8, hdr + BY - 8), "PC", font=fh, fill=(150, 200, 255))
    d.text((8 + CW + 8, hdr + BY - 8), "MERC", font=fh, fill=(255, 190, 120))
    d.line((0, hdr + BY, W, hdr + BY), fill=(90, 190, 200, 255), width=1)
    rgba = load_native(sex, j, 0)
    meta = native_meta(sex, 0, j)
    for ci, (kind, xoff) in enumerate((("pc", 64), ("merc", 64 + CW + 8))):
        cell = Image.new("RGBA", (CW, CH), (0, 0, 0, 0))
        paste_anchored(cell, rgba, meta["ox"], meta["oy"], 66, BY, 2.0, None if kind == "pc" else cls)
        img.alpha_composite(cell, (xoff, hdr))
    d.text((8, H - 18), "same frame, same tick, same origin; cyan = foot point", font=fsm, fill=(140, 150, 162))
    return img.convert("RGB")


def build_gifs():
    cls, sex = SHOW["class"], SHOW["sex"]
    all_frames, all_durs = [], []
    per = {}
    for name, key in SHOW["actions"]:
        aid, frames, loop, label = SEQ[key]
        frs, durs = [], []
        for t, j in enumerate(frames):
            frs.append(render_gif_frame(cls, sex, name, key, t, j, frames))
            if name == "die" and t == len(frames) - 1:
                durs.append(900)
            else:
                durs.append(int(round(TICK_MS)))
        per[name] = (frs, durs)
        out = DOCS / f"MERC-ANIM-d0-{name}.gif"
        frs[0].save(out, save_all=True, append_images=frs[1:], duration=durs, loop=0, disposal=2, optimize=False)
        print("saved", out, len(frs))
        all_frames += frs
        all_durs += durs
    out = DOCS / "MERC-ANIM-PREVIEW-d0.gif"
    all_frames[0].save(out, save_all=True, append_images=all_frames[1:], duration=all_durs, loop=0, disposal=2, optimize=False)
    print("saved", out, len(all_frames), sum(all_durs), "ms")


if __name__ == "__main__":
    m = build_contact()
    build_gifs()
    # short console summary
    for k, v in m.items():
        print(k, "frames", v["frames"], "footCx spread raw", v["footCxSpreadRaw"], "bottom spread raw", v["bottomSpreadRaw"])
