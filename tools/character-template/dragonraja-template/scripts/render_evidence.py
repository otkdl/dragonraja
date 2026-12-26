"""Render the MERC-ART-TEMPLATE evidence images (all OFFLINE composites; NOT live screenshots).

Outputs in evidence/:
  after_<cls>_states_gamescale_2x.png      new art: 8 dirs x 6 states, game 2x scale, native silhouette shadow
  before_after_<cls>_idle_walk_bar_2x.png  V5 baseline (soft oval shadow) vs new (native shadow)
  shadow_native_vs_merc_2x.png             native default male/female shadows vs old oval vs new silhouette
  idle_frames_<cls>_2x.png + idle_<cls>_8dir_anim.gif   (4 frames, 267 ms each)
  bar_frames_<cls>_2x.png  + bar_<cls>_8dir_anim.gif    (2 frames, 534 ms each; stool/feet frozen)
  stand_sit_compare_2x.png                 before/after idle d0 vs bar d0 with body metrics
  bust_preview_2x.png                      before (iso crop) vs after (2001 card) 168x196
  template_to_result.png                   gender base template -> one-shot repaint -> cut result
"""
import json, pathlib, sys, struct
import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = pathlib.Path(r"D:\BuildTools\merc-art-template-assets")
OUT = ROOT / "out"; BASE = ROOT / "baseline"; EV = ROOT / "evidence"; SEED = ROOT / "seeds"; TPL = ROOT / "templates"
CLASSES = ["warrior", "mage", "priest", "rogue"]
CN = {"warrior": "战士", "mage": "法师", "priest": "祭司", "rogue": "盗贼"}
STATES = ["idle", "walk", "battle", "attack1", "attack2", "bar"]
KNOWN = 0.304  # kWorldH(76) / 250
FONT = r"C:\Windows\Fonts\msyh.ttc"


def font(sz):
    try:
        return ImageFont.truetype(FONT, sz)
    except Exception:
        return ImageFont.load_default()


def load_raw(path):
    return np.frombuffer(pathlib.Path(path).read_bytes(), dtype=np.uint8).reshape(768, 768, 4)


def cell_of(raw, d):
    return raw[(d // 4) * 384:(d // 4) * 384 + 384, (d % 4) * 192:(d % 4) * 192 + 192]


def premult_resize(rgba, w, h):
    arr = rgba.astype(np.float32)
    a = arr[..., 3:4] / 255.0
    pre = np.concatenate([arr[..., :3] * a, arr[..., 3:4]], axis=2)
    im = Image.fromarray(np.clip(pre, 0, 255).astype(np.uint8), "RGBA").resize((max(1, w), max(1, h)), Image.LANCZOS)
    out = np.asarray(im).astype(np.float32)
    aa = np.clip(out[..., 3:4], 1e-3, 255.0)
    rgb = np.where(out[..., 3:4] > 0, out[..., :3] * (255.0 / aa), 0)
    return np.dstack([np.clip(rgb, 0, 255), out[..., 3:4]]).astype(np.uint8)


def blend(canvas, img, x, y):
    H, W = canvas.shape[:2]; h, w = img.shape[:2]
    x0, y0 = max(0, x), max(0, y); x1, y1 = min(W, x + w), min(H, y + h)
    if x1 <= x0 or y1 <= y0:
        return
    src = img[y0 - y:y1 - y, x0 - x:x1 - x].astype(np.float32)
    a = src[..., 3:4] / 255.0
    dst = canvas[y0:y1, x0:x1].astype(np.float32)
    canvas[y0:y1, x0:x1] = np.clip(src[..., :3] * a + dst * (1 - a), 0, 255).astype(np.uint8)


def darken_silhouette(canvas, alpha, x, y, factor=0.5):
    H, W = canvas.shape[:2]; h, w = alpha.shape[:2]
    x0, y0 = max(0, x), max(0, y); x1, y1 = min(W, x + w), min(H, y + h)
    if x1 <= x0 or y1 <= y0:
        return
    cov = alpha[y0 - y:y1 - y, x0 - x:x1 - x].astype(np.float32) / 255.0
    dst = canvas[y0:y1, x0:x1].astype(np.float32)
    canvas[y0:y1, x0:x1] = np.clip(dst * (1.0 - factor * cov[..., None]), 0, 255).astype(np.uint8)


def oval_shadow(canvas, cx, footY, targetW, zoom=1.0):
    """OLD V5 shadow (GmDevMercVisual.cpp 50ee8f7 DrawGroundShadow): rx=clamp(W*3/5,10,22), ry=4, cy=footY-2, a=96*(1-q), colour (12,10,8)."""
    rx = min(22, max(10, targetW * 3 // 5)); ry = 4
    rx = int(round(rx * zoom)); ry = int(round(ry * zoom)); cy = int(round(footY - 2 * zoom))
    for dy in range(-ry, ry + 1):
        yy = cy + dy
        if yy < 0 or yy >= canvas.shape[0]:
            continue
        v = dy / float(ry)
        for dx in range(-rx, rx + 1):
            xx = cx + dx
            if xx < 0 or xx >= canvas.shape[1]:
                continue
            q = (dx / float(rx)) ** 2 + v * v
            if q >= 1.0:
                continue
            a = int(96.0 * (1.0 - q) + 0.5) / 255.0
            canvas[yy, xx] = np.clip(np.array([12, 10, 8], dtype=np.float32) * a + canvas[yy, xx].astype(np.float32) * (1 - a), 0, 255).astype(np.uint8)


def draw_merc(canvas, raw, state, d, ax, ay, zoom=1.0, shadow="native", shadow_state=None, bar=False, shadow_raw=None):
    """draw one raw cell with anchor (ax,ay); zoom relative to 1:1 game scale (kWorldH=76)."""
    cell = cell_of(raw, d)
    scale = KNOWN * zoom
    tw, th = max(1, int(round(192 * scale))), max(1, int(round(384 * scale)))
    rs = premult_resize(cell, tw, th)
    bx = int(round(ax - 96 * scale)); by = int(round(ay - 362 * scale))
    if shadow == "native":
        scell = cell_of(shadow_raw if shadow_raw is not None else raw, d)
        al = Image.fromarray(scell[..., 3], "L").resize((tw, th), Image.LANCZOS)
        half = 76.0 * zoom / 2.0
        dx = int(round(half)); dy = int(round(half - 5))
        darken_silhouette(canvas, np.asarray(al), bx + dx, by + dy)
    elif shadow == "oval":
        oval_shadow(canvas, int(ax), int(ay), 40 if bar else 30, zoom=zoom)
    blend(canvas, rs, bx, by)


def parse_spr(fn):
    b = (pathlib.Path(r"D:\DragonRajaClient\Char") / fn).read_bytes()
    no = struct.unpack_from("<h", b, 0)[0]; n = no // 8; off = 2 + no * 4
    out = {}
    for d in range(8):
        for j in range(n):
            size = struct.unpack_from("<I", b, off)[0]; off += 4
            if size == 0:
                out[(d, j)] = None; continue
            xl, yl, ox, oy = struct.unpack_from("<hhhh", b, off); off += 8
            sz = struct.unpack_from("<I", b, off)[0]; off += 4
            out[(d, j)] = (xl, yl, ox, oy, b[off:off + sz]); off += sz
    return out, n


def decode_spr(w, h, data):
    rgb = np.zeros((h, w, 3), dtype=np.uint8); a = np.zeros((h, w), dtype=bool); p = 0; rows = 0
    while p + 2 <= len(data) and rows < h:
        x = 0
        while p + 2 <= len(data) and struct.unpack_from("<H", data, p)[0] != 0xFFFF:
            skip, leng = struct.unpack_from("<HH", data, p); p += 4; x += skip // 2; n = leng // 2
            for k in range(n):
                if p + 2 * k + 2 <= len(data) and 0 <= x + k < w:
                    v = struct.unpack_from("<H", data, p + 2 * k)[0]
                    rgb[rows, x + k] = (((v >> 11) & 31) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31)
                    a[rows, x + k] = True
            x += n; p += leng
        if p + 2 <= len(data) and struct.unpack_from("<H", data, p)[0] == 0xFFFF:
            p += 2
        rows += 1
    return rgb, a


def draw_native(canvas, sp, d, j, ax, ay, zoom=1.0):
    """default base frame j with native PC shadow: silhouette shifted (yl/2-1, yl/2-3), 50% darken."""
    xl, yl, ox, oy, data = sp[(d, j)]
    rgb, a = decode_spr(xl, yl, data)
    ys, xs = np.where(a)
    x0, x1, y0, y1 = int(xs.min()), int(xs.max()) + 1, int(ys.min()), int(ys.max()) + 1
    crop = np.dstack([rgb[y0:y1, x0:x1], (a[y0:y1, x0:x1] * 255).astype(np.uint8)])
    tw, th = max(1, int(round((x1 - x0) * zoom))), max(1, int(round((y1 - y0) * zoom)))
    rs = premult_resize(crop, tw, th)
    bx = int(round(ax - (x1 - x0) * zoom / 2.0)); by = int(round(ay - (y1 - y0) * zoom))
    dx = int(round((yl / 2.0 - 1) * zoom)); dy = int(round((yl / 2.0 - 3) * zoom))
    al = Image.fromarray(crop[..., 3], "L").resize((tw, th), Image.LANCZOS)
    darken_silhouette(canvas, np.asarray(al), bx + dx, by + dy)
    blend(canvas, rs, bx, by)


def new_canvas(W, H, bg=(62, 68, 48)):
    c = np.zeros((H, W, 3), dtype=np.uint8); c[:] = bg
    return c


# ---------------- A: after contact per class ----------------
def render_after_contacts():
    for cls in CLASSES:
        raws = {st: load_raw(OUT / f"gm_merc_{cls}_{st}.rgba") for st in STATES}
        colW, rowH = 168, 208; left = 88; top = 34
        W = left + 8 * colW; H = top + 6 * rowH
        c = new_canvas(W, H)
        for di in range(8):
            for st in STATES:
                r = STATES.index(st)
                ax = left + di * colW + colW // 2; ay = top + r * rowH + 156
                draw_merc(c, raws[st], st, di, ax, ay, zoom=2.0, shadow="native", bar=(st == "bar"))
        im = Image.fromarray(c); dr = ImageDraw.Draw(im); f = font(14); fb = font(16)
        for st in STATES:
            r = STATES.index(st)
            dr.text((6, top + r * rowH + 70), st, fill=(255, 236, 160), font=fb)
        for di in range(8):
            dr.text((left + di * colW + colW // 2 - 22, 8), f"d{di}", fill=(255, 236, 160), font=f)
        dr.text((left, H - 20), f"{CN[cls]} {cls} | NEW one-shot template art, 8 dirs x 6 states @ game 2x (kWorldH=76), native silhouette shadow", fill=(220, 225, 200), font=f)
        im.save(EV / f"after_{cls}_states_gamescale_2x.png")


# ---------------- B: before (V5 iso) vs after ----------------
def render_before_after():
    for cls in CLASSES:
        b = {st: load_raw(BASE / f"gm_merc_{cls}_{st}.rgba") for st in STATES}
        a = {st: load_raw(OUT / f"gm_merc_{cls}_{st}.rgba") for st in STATES}
        colW, rowH = 168, 204; left = 104; top = 32
        rows = [("idle", "before"), ("idle", "after"), ("walk", "before"), ("walk", "after"), ("bar", "before"), ("bar", "after")]
        W = left + 8 * colW; H = top + len(rows) * rowH
        c = new_canvas(W, H)
        for ri, (st, which) in enumerate(rows):
            raw = b if which == "before" else a
            for di in range(8):
                ax = left + di * colW + colW // 2; ay = top + ri * rowH + 150
                if which == "before":
                    draw_merc(c, raw[st], st, di, ax, ay, zoom=2.0, shadow="oval", bar=(st == "bar"))
                else:
                    draw_merc(c, raw[st], st, di, ax, ay, zoom=2.0, shadow="native", bar=(st == "bar"))
        im = Image.fromarray(c); dr = ImageDraw.Draw(im); f = font(14); fb = font(15)
        for ri, (st, which) in enumerate(rows):
            col = (245, 160, 150) if which == "before" else (160, 235, 170)
            dr.text((6, top + ri * rowH + 60), f"{which}\n{st}", fill=col, font=fb)
        for di in range(8):
            dr.text((left + di * colW + colW // 2 - 18, 8), f"d{di}", fill=(255, 236, 160), font=f)
        dr.text((left, H - 20), f"{CN[cls]} {cls} | BEFORE = V5 50ee8f7 iso art + soft oval shadow | AFTER = template one-shot art + native silhouette shadow", fill=(220, 225, 200), font=f)
        im.save(EV / f"before_after_{cls}_idle_walk_bar_2x.png")


# ---------------- C: shadow native vs merc ----------------
def render_shadow():
    male, _ = parse_spr("001000.spr"); female, _ = parse_spr("000000.spr")
    W, H = 1320, 760
    c = new_canvas(W, H, bg=(66, 82, 54))
    for i in range(0, W, 64):
        c[:, i:i + 4] = (58, 74, 48)
    for j in range(0, H, 64):
        c[j:j + 4, :] = (58, 74, 48)
    draw_native(c, male, 0, 1, 190, 250, zoom=2.6)
    draw_native(c, female, 0, 1, 470, 250, zoom=2.6)
    old = load_raw(BASE / "gm_merc_warrior_idle.rgba"); new = load_raw(OUT / "gm_merc_warrior_idle.rgba")
    draw_merc(c, old, "idle", 0, 790, 250, zoom=2.6, shadow="oval")
    draw_merc(c, new, "idle", 0, 1110, 250, zoom=2.6, shadow="native")
    draw_native(c, male, 0, 56, 190, 610, zoom=2.6)
    draw_native(c, female, 0, 56, 470, 610, zoom=2.6)
    oldb = load_raw(BASE / "gm_merc_warrior_bar.rgba"); newb = load_raw(OUT / "gm_merc_warrior_bar.rgba")
    draw_merc(c, oldb, "bar", 0, 790, 610, zoom=2.6, shadow="oval", bar=True)
    draw_merc(c, newb, "bar", 0, 1110, 610, zoom=2.6, shadow="native", bar=True)
    im = Image.fromarray(c); dr = ImageDraw.Draw(im); f = font(15); fs = font(13)
    labels = [("默认男 001000 j1 | 原生 PC 影: 剪影50%暗 + (+32,+30) (yl=66)", 20, 16),
              ("默认女 000000 j1 | 原生 PC 影 (+32,+30) (yl=67)", 300, 16),
              ("佣兵 旧 V5: 软椭圆影 rx=18 ry=4 a=96 居中脚下 <- BEFORE", 660, 16),
              ("佣兵 新: 原生 NPC 影 剪影50%暗 +(+38,+33) (yl=76, -5) <- AFTER", 990, 16),
              ("默认男 坐姿 j56 (33x64) 原生影", 20, 400),
              ("默认女 坐姿 j56 (19x62) 原生影", 300, 400),
              ("佣兵 bar 旧: 软椭圆 rx=22 <- BEFORE", 660, 400),
              ("佣兵 bar 新: 原生剪影影 (+38,+33); ST_BAR 基帧 -> 呼吸时影子不动", 990, 400)]
    for t, x, y in labels:
        dr.text((x, y), t, fill=(255, 240, 180), font=fs)
    dr.text((20, 470), "原生公式: PutCompressedImageShadow -> PutCmprsImgNOTClipingShadow565: x+=yl/2, y+=yl/2, dst=(dst&0xF7DE)>>1 (~50% darken, silhouette copy). NOT a soft oval.", fill=(235, 240, 220), font=f)
    dr.text((20, H - 26), "Merc/NPC path offset (0,-5) -> shift (+yk/2, +yk/2-5) with yk=world frame height 76 -> (+38,+33). body baseline = 362.", fill=(235, 240, 220), font=f)
    im.save(EV / "shadow_native_vs_merc_2x.png")


# ---------------- D: idle + bar frames / gifs ----------------
def render_anim():
    for cls in CLASSES:
        frames_raw = [load_raw(OUT / f"gm_merc_{cls}_idle{s}.rgba") for s in ["", "1", "2", "3"]]
        base_raw = frames_raw[0]
        colW, rowH = 160, 190; left = 96; top = 30
        W = left + 8 * colW; H = top + 4 * rowH
        c = new_canvas(W, H)
        for fi, fr in enumerate(frames_raw):
            for di in range(8):
                ax = left + di * colW + colW // 2; ay = top + fi * rowH + 140
                draw_merc(c, fr, "idle", di, ax, ay, zoom=2.0, shadow="native", shadow_raw=base_raw)
        im = Image.fromarray(c); dr = ImageDraw.Draw(im); f = font(14); fb = font(15)
        for fi, nm in enumerate(["idle", "idle1 (+3)", "idle2 (+6)", "idle3 (+3)"]):
            dr.text((4, top + fi * rowH + 60), nm, fill=(255, 236, 160), font=fb)
        for di in range(8):
            dr.text((left + di * colW + colW // 2 - 18, 8), f"d{di}", fill=(255, 236, 160), font=f)
        dr.text((left, H - 20), f"{CN[cls]} {cls} | idle breathing 4 frames, lift 0/+3/+6/+3 raw px, 267 ms each = 1068 ms; idle1==idle3 -> 3 distinct poses; rows>=287 (boots/legs) byte-identical; shadow = base idle frame", fill=(225, 230, 205), font=f)
        im.save(EV / f"idle_frames_{cls}_2x.png")
        gw, gh = 8 * 110, 160; z = 1.4; gif_frames = []
        for fi, fr in enumerate(frames_raw):
            gc = new_canvas(gw, gh)
            for di in range(8):
                draw_merc(gc, fr, "idle", di, 55 + di * 110, 128, zoom=z, shadow="native", shadow_raw=base_raw)
            gim = Image.fromarray(gc); dd = ImageDraw.Draw(gim); dd.text((4, 2), f"{cls} idle frame {fi} (+{[0,3,6,3][fi]} raw)", fill=(255, 240, 180), font=font(12))
            gif_frames.append(gim)
        gif_frames[0].save(EV / f"idle_{cls}_8dir_anim.gif", save_all=True, append_images=gif_frames[1:], duration=267, loop=0, optimize=False)

        b0 = load_raw(OUT / f"gm_merc_{cls}_bar.rgba"); b2 = load_raw(OUT / f"gm_merc_{cls}_bar2.rgba")
        colW2, rowH2 = 160, 200; top2 = 30
        W2 = left + 8 * colW2; H2 = top2 + 2 * rowH2
        c2 = new_canvas(W2, H2)
        for fi, fr in enumerate([b0, b2]):
            for di in range(8):
                ax = left + di * colW2 + colW2 // 2; ay = top2 + fi * rowH2 + 146
                draw_merc(c2, fr, "bar", di, ax, ay, zoom=2.0, shadow="native", shadow_raw=b0, bar=True)
        im2 = Image.fromarray(c2); dr2 = ImageDraw.Draw(im2)
        for fi, nm in enumerate(["bar", "bar2 (+5; rows>=270 frozen)"]):
            dr2.text((4, top2 + fi * rowH2 + 60), nm, fill=(255, 236, 160), font=fb)
        for di in range(8):
            dr2.text((left + di * colW2 + colW2 // 2 - 18, 8), f"d{di}", fill=(255, 236, 160), font=f)
        dr2.text((left, H2 - 20), f"{CN[cls]} {cls} | bar stable 2-frame breathing: same base, rows>=270 (stool/seat/hips/thighs/boots) BYTE-IDENTICAL, upper body +5 raw px, 534 ms/frame", fill=(225, 230, 205), font=f)
        im2.save(EV / f"bar_frames_{cls}_2x.png")
        gif2 = []
        for fi, fr in enumerate([b0, b2]):
            gc = new_canvas(gw, gh)
            for di in range(8):
                draw_merc(gc, fr, "bar", di, 55 + di * 110, 128, zoom=z, shadow="native", shadow_raw=b0, bar=True)
            gim = Image.fromarray(gc); dd = ImageDraw.Draw(gim); dd.text((4, 2), f"{cls} bar frame {fi} (stool/feet frozen)", fill=(255, 240, 180), font=font(12))
            gif2.append(gim)
        gif2[0].save(EV / f"bar_{cls}_8dir_anim.gif", save_all=True, append_images=gif2[1:], duration=534, loop=0, optimize=False)


# ---------------- E: stand vs sit compare ----------------
def old_portrait_card(ci, cls):
    raw = load_raw(BASE / f"gm_merc_{cls}_idle.rgba"); cell = cell_of(raw, 0)
    BG = {1: (32, 27, 27), 2: (25, 29, 29), 3: (35, 36, 29), 4: (29, 24, 21)}
    ACC = {1: (176, 62, 44), 2: (68, 158, 190), 3: (212, 184, 120), 4: (208, 116, 50)}
    w, h = 168, 196; bg, acc = BG[ci], ACC[ci]
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32); ty = yy / (h - 1); tx = xx / (w - 1)
    d = (tx - .5) ** 2 * 2.2 + (ty - .62) ** 2 * 1.7; g = np.clip(1 - d, 0, 1) ** 2
    card = np.zeros((h, w, 3), dtype=np.float32)
    for k in range(3):
        card[..., k] = bg[k] * (.72 + .28 * ty) + acc[k] * .30 * g
    img = Image.fromarray(np.clip(card, 0, 255).astype(np.uint8), "RGB").convert("RGBA")
    rows = np.nonzero((cell[..., 3] > 64).any(axis=1))[0]; top = int(rows.min()) if len(rows) else 134
    sx0, sx1 = 96 - 60, 96 + 60; sy0 = max(0, top - 8); sy1 = min(384, sy0 + 120)
    inset = 10; bw = 2; availW = w - 2 * inset; availH = h - 2 * inset
    s = min(availH / float(sy1 - sy0), availW / float(sx1 - sx0))
    crop = Image.fromarray(cell[sy0:sy1, sx0:sx1], "RGBA"); tw, th = max(1, int(round(120 * s))), max(1, int(round(120 * s)))
    crop = crop.resize((tw, th), Image.LANCZOS)
    dx = int(round(w / 2 - tw / 2)); dy = int(round(h - inset + 2 - th))
    layer = Image.new("RGBA", (w, h), (0, 0, 0, 0)); layer.alpha_composite(crop, (max(bw, dx), max(bw, dy)))
    img = Image.alpha_composite(img, layer); pix = np.asarray(img).copy()
    for k in range(bw):
        pix[k, k:w - k, :3] = (146, 110, 58); pix[h - 1 - k, k:w - k, :3] = (74, 54, 30)
        pix[k:h - k, k, :3] = (146, 110, 58); pix[k:h - k, w - 1 - k, :3] = (146, 110, 58)
    return pix.astype(np.uint8)


def render_stand_sit():
    m = json.loads((EV / "verify_template.json").read_text(encoding="utf-8"))
    ss = m["stand_sit"]
    colW, rowH = 196, 236; left = 86; top = 30
    W = left + 4 * colW; H = top + 4 * rowH
    c = new_canvas(W, H)
    for ci, cls in enumerate(CLASSES):
        row = top + ci * rowH
        b_idle = load_raw(BASE / f"gm_merc_{cls}_idle.rgba"); b_bar = load_raw(BASE / f"gm_merc_{cls}_bar.rgba")
        a_idle = load_raw(OUT / f"gm_merc_{cls}_idle.rgba"); a_bar = load_raw(OUT / f"gm_merc_{cls}_bar.rgba")
        draw_merc(c, b_idle, "idle", 0, left + colW // 2, row + 172, zoom=2.0, shadow="oval")
        draw_merc(c, b_bar, "bar", 0, left + colW + colW // 2, row + 172, zoom=2.0, shadow="oval", bar=True)
        draw_merc(c, a_idle, "idle", 0, left + 2 * colW + colW // 2, row + 172, zoom=2.0, shadow="native")
        draw_merc(c, a_bar, "bar", 0, left + 3 * colW + colW // 2, row + 172, zoom=2.0, shadow="native", bar=True)
    im = Image.fromarray(c); dr = ImageDraw.Draw(im); fb = font(16)
    for ci, cls in enumerate(CLASSES):
        row = top + ci * rowH
        dr.text((4, row + 60), f"{CN[cls]}\n{cls}", fill=(255, 236, 160), font=fb)
        for k, (which, st) in enumerate([("before", "idle"), ("before", "bar"), ("after", "idle"), ("after", "bar")]):
            mt = ss[which][cls][st]; rt = ss[which][cls]["ratios"]
            txt = f"{which} {st} d0\nh={mt['h']} head_w={mt['head_w']} sh_w={mt['shoulder_w']}"
            if st == "bar":
                txt += f"\nratios h={rt['h']} hw={rt['head_w']} hh={rt['head_h']} sh={rt['shoulder_w']}"
            dr.multiline_text((left + k * colW + 4, row + 4), txt, fill=(235, 240, 220), font=font(10), spacing=2)
    dr.text((4, H - 20), "Stand vs Sit: before (V5 iso, oval shadow) bar body clearly smaller; after (template common scale, bar x1.07): same body scale, stool included; shadow native.", fill=(225, 230, 205), font=font(12))
    im.save(EV / "stand_sit_compare_2x.png")


# ---------------- F: bust preview ----------------
def render_bust():
    W, H = 4 * (336 + 24) + 24, 2 * (392 + 64) + 70
    c = new_canvas(W, H, bg=(24, 22, 20))
    im = Image.fromarray(c); dr = ImageDraw.Draw(im); f = font(15); fb = font(17)
    dr.text((16, 10), "职业窗 168x196 立绘 (2x): 上=BEFORE (V5 iso idle d0 裁剪)   下=AFTER (2001 设定美型写实 bust 卡, 独立于世界 sprite)", fill=(255, 236, 170), font=fb)
    for ci, cls in enumerate(CLASSES, 1):
        x = 24 + (ci - 1) * (336 + 24)
        old = Image.fromarray(old_portrait_card(ci, cls), "RGBA").resize((336, 392), Image.LANCZOS)
        new = Image.open(EV / f"bust_{cls}_168x196.png").convert("RGB").resize((336, 392), Image.LANCZOS)
        im.paste(old.convert("RGB"), (x, 50)); im.paste(new, (x, 50 + 392 + 60))
        dr.text((x + 4, 50 + 392 + 6), f"{CN[cls]} {cls} BEFORE (iso crop)", fill=(240, 160, 150), font=f)
        dr.text((x + 4, 50 + 392 + 60 + 392 + 8), f"{CN[cls]} {cls} AFTER (2001 bust card)", fill=(160, 235, 170), font=f)
    im.save(EV / "bust_preview_2x.png")


# ---------------- G: template -> result ----------------
def render_template_to_result():
    items = [("templates/base_male_repaint_8x6.png", "默认男素体模板 8向x6态 (001000.spr)"),
             ("seeds/warrior_once.png", "战士: 男模板 1次重绘 -> 整套角色"),
             ("templates/base_female_repaint_8x6.png", "默认女素体模板 8向x6态 (000000.spr)"),
             ("seeds/priest_once.png", "祭司: 女模板 1次重绘 -> 整套角色")]
    S = 520; W = 2 * S + 36; H = 2 * (S + 44) + 20
    c = new_canvas(W, H, bg=(26, 24, 22))
    im = Image.fromarray(c); dr = ImageDraw.Draw(im); f = font(15)
    for i, (rel, label) in enumerate(items):
        x = 12 + (i % 2) * (S + 12); y = 12 + (i // 2) * (S + 44)
        t = Image.open(ROOT / rel).convert("RGB").resize((S, S), Image.LANCZOS)
        im.paste(t, (x, y + 24)); dr.text((x + 2, y + 3), label, fill=(255, 236, 170), font=f)
    im.save(EV / "template_to_result.png")


if __name__ == "__main__":
    which = sys.argv[1] if len(sys.argv) > 1 else "all"
    if which in ("all", "contacts"):
        render_after_contacts(); print("contacts done", flush=True)
    if which in ("all", "beforeafter"):
        render_before_after(); print("before/after done", flush=True)
    if which in ("all", "shadow"):
        render_shadow(); print("shadow done", flush=True)
    if which in ("all", "anim"):
        render_anim(); print("anim done", flush=True)
    if which in ("all", "standsit"):
        render_stand_sit(); print("stand/sit done", flush=True)
    if which in ("all", "bust"):
        render_bust(); print("bust done", flush=True)
    if which in ("all", "tpl"):
        render_template_to_result(); print("template done", flush=True)
