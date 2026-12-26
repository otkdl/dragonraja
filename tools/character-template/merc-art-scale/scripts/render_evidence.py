"""MERC-ART-SCALE offline evidence renderer.

Replicates the runtime draw path of GmDevMercVisual_DrawNpc (3x3 supersampled
alpha blend onto RGB565, shared anchor (96,362), DrawGroundShadow) at 1280x720
1:1 so the BEFORE/AFTER frames, displacement table and loop GIFs are pixel
faithful without needing the game window.

BEFORE: MERC-ART-2001 raw + old draw (kWorldH=66, bar/bardrink alternate 650ms)
AFTER : scale-assets/out (despilled+sharpened raw, alpha unchanged) + new draw
        (kWorldH=76, single fixed bar base for both states).
"""
import json, os, pathlib, struct
import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = pathlib.Path(r'D:\BuildTools\merc-art-scale-assets')
EV = ROOT / 'evidence'
EV.mkdir(exist_ok=True)
OLD = pathlib.Path(r'D:\BuildTools\merc-art-2001-assets\out')
NEW = ROOT / 'out'
CLS = ['warrior', 'mage', 'priest', 'rogue']
CN = {'warrior': '战士', 'mage': '法师', 'priest': '祭司', 'rogue': '盗贼'}
K = 96, 362, 768
OLD_SCALE = 66.0 / 250.0
NEW_SCALE = 76.0 / 250.0
BG = (46, 39, 31)

def load(path):
    return np.frombuffer(pathlib.Path(path).read_bytes(), dtype=np.uint8).reshape(768, 768, 4)

def to565(r, g, b):
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)

def from565(v):
    return (((v >> 11) & 31) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31)

def new_canvas(w, h, bg=BG):
    c = np.zeros((h, w), dtype=np.uint16)
    c[:] = to565(*bg)
    return c

def shadow(canvas, cx, footY, targetW):
    h, w = canvas.shape
    rx = max(10, min(22, targetW * 3 // 5)); ry = 4; cy = footY - 2
    for dy in range(-ry, ry + 1):
        y = cy + dy
        if y < 0 or y >= h: continue
        v = dy / ry
        for dx in range(-rx, rx + 1):
            x = cx + dx
            if x < 0 or x >= w: continue
            u = dx / rx; q = u * u + v * v
            if q >= 1.0: continue
            a = int(96.0 * (1.0 - q) + 0.5)
            if a <= 0: continue
            dr, dg, db = from565(int(canvas[y, x]))
            rr = (12 * a + dr * (255 - a)) // 255
            gg = (10 * a + dg * (255 - a)) // 255
            bb = (8 * a + db * (255 - a)) // 255
            canvas[y, x] = to565(rr, gg, bb)

def blend(canvas, sheet, d, ax, ay, scale):
    h, w = canvas.shape
    col, row = d % 4, d // 4
    cell = sheet[row * 384:(row + 1) * 384, col * 192:(col + 1) * 192].astype(np.int32)
    cellX = ax - 96 * scale; cellY = ay - 362 * scale
    x0 = max(0, int(cellX)); y0 = max(0, int(cellY))
    x1 = min(w, int(cellX + 192 * scale) + 1); y1 = min(h, int(cellY + 384 * scale) + 1)
    if x0 >= x1 or y0 >= y1: return
    px = np.arange(x0, x1); py = np.arange(y0, y1)
    uc = ((px + 0.5 - cellX) / scale)[None, :]
    vc = ((py + 0.5 - cellY) / scale)[:, None]
    sub = 1.0 / scale / 3.0
    sumA = np.zeros((len(py), len(px)), dtype=np.int64)
    sumR = np.zeros_like(sumA); sumG = np.zeros_like(sumA); sumB = np.zeros_like(sumA)
    for j in (-1, 0, 1):
        sy = np.clip((vc + j * sub).astype(np.int32), 0, 383)
        for i in (-1, 0, 1):
            sx = np.clip((uc + i * sub).astype(np.int32), 0, 191)
            p = cell[sy, sx]
            a = p[..., 3].astype(np.int64)
            sumA += a
            sumR += p[..., 0].astype(np.int64) * a
            sumG += p[..., 1].astype(np.int64) * a
            sumB += p[..., 2].astype(np.int64) * a
    a8 = sumA // 9
    m = a8 > 0
    if not m.any(): return
    den = np.maximum(sumA, 1)
    sr = np.where(sumA > 0, sumR // den, 0)
    sg = np.where(sumA > 0, sumG // den, 0)
    sb = np.where(sumA > 0, sumB // den, 0)
    sub_c = canvas[y0:y1, x0:x1].astype(np.int64)
    dr = ((sub_c >> 11) & 31) * 255 // 31
    dg = ((sub_c >> 5) & 63) * 255 // 63
    db = (sub_c & 31) * 255 // 31
    aa = np.where(m, a8, 0)
    rr = np.clip((sr * aa + dr * (255 - aa)) // 255, 0, 255)
    gg = np.clip((sg * aa + dg * (255 - aa)) // 255, 0, 255)
    bb = np.clip((sb * aa + db * (255 - aa)) // 255, 0, 255)
    out = ((rr >> 3) << 11) | ((gg >> 2) << 5) | (bb >> 3)
    canvas[y0:y1, x0:x1] = np.where(m, out, canvas[y0:y1, x0:x1])

def to_rgb(canvas):
    v = canvas.astype(np.int32)
    r = ((v >> 11) & 31) * 255 // 31; g = ((v >> 5) & 63) * 255 // 63; b = (v & 31) * 255 // 31
    return np.dstack([r, g, b]).astype(np.uint8)

def render(sheet, d, scale, shadowW=None, cw=150, ch=150, ax=75, footY=132):
    c = new_canvas(cw, ch)
    if shadowW:
        shadow(c, ax, footY, shadowW)
    blend(c, sheet, d, ax, footY, scale)
    return c, to_rgb(c)

def alpha_mask(img, bg=BG, th=18):
    d = np.abs(img.astype(np.int16) - np.array(bg, dtype=np.int16)).max(axis=2)
    return d > th

# ---------------------------------------------------------------- raw / screen metrics
raw_stats = json.loads((EV / 'raw_cell_stats.json').read_text())

def raw_ext(cell, th=40):
    ys, xs = np.where(cell[..., 3] > th)
    return dict(top=int(ys.min()), bottom=int(ys.max()) + 1, cx=float(xs.mean()), cy=float(ys.mean()),
                left=int(xs.min()), right=int(xs.max()) + 1, n=int(len(xs)))

def alpha_overlap(cell, y0, y1):
    m = cell[y0:y1, :, 3] > 40
    ys, xs = np.where(m)
    return (float(xs.mean()), int(len(xs))) if len(xs) else (0.0, 0)

rows = []
for cls in CLS:
    sb = load(OLD / f'gm_merc_{cls}_bar.rgba'); sd = load(OLD / f'gm_merc_{cls}_bardrink.rgba')
    for d in range(8):
        cb = sb[(d // 4) * 384:(d // 4 + 1) * 384, (d % 4) * 192:(d % 4 + 1) * 192]
        cd = sd[(d // 4) * 384:(d // 4 + 1) * 384, (d % 4) * 192:(d % 4 + 1) * 192]
        eb = raw_ext(cb); ed = raw_ext(cd)
        # body = head..hip rows (top..300), stool/legs = rows 300..362
        bcx, bn = alpha_overlap(cb, 300, 363); dcx, dn = alpha_overlap(cd, 300, 363)
        ucx, un = alpha_overlap(cb, 0, 300); vcx, vn = alpha_overlap(cd, 0, 300)
        # display-space diff at the OLD 66px scale (what the user saw)
        c1, i1 = render(sb, d, OLD_SCALE); c2, i2 = render(sd, d, OLD_SCALE)
        diff = np.abs(i1.astype(np.int16) - i2.astype(np.int16)).max(axis=2) > 24
        m1 = alpha_mask(i1); m2 = alpha_mask(i2)
        union = m1 | m2
        ys, xs = np.where(diff)
        bbox = [int(xs.min()), int(ys.min()), int(xs.max()) + 1, int(ys.max()) + 1] if len(xs) else None
        rows.append(dict(cls=cls, d=d,
                         raw=dict(dTop=ed['top'] - eb['top'], dBottom=ed['bottom'] - eb['bottom'],
                                  dCx=round(ed['cx'] - eb['cx'], 1), dCy=round(ed['cy'] - eb['cy'], 1),
                                  body_cx=round(vcx - ucx, 1), low_cx=round(dcx - bcx, 1),
                                  bar=[eb['top'], eb['bottom'], round(eb['cx'], 1)],
                                  drink=[ed['top'], ed['bottom'], round(ed['cx'], 1)]),
                         screen_old=dict(dTop=round((ed['top'] - eb['top']) * OLD_SCALE, 2),
                                         dBottom=round((ed['bottom'] - eb['bottom']) * OLD_SCALE, 2),
                                         dCx=round((ed['cx'] - eb['cx']) * OLD_SCALE, 2)),
                         diff_px=int(diff.sum()), union_px=int(union.sum()),
                         diff_frac=round(float(diff.sum()) / max(1, int(union.sum())), 3),
                         diff_bbox=bbox))

# per-class summary
summary = {}
for cls in CLS:
    rr = [r for r in rows if r['cls'] == cls]
    summary[cls] = dict(
        raw_dTop_min=min(r['raw']['dTop'] for r in rr), raw_dTop_max=max(r['raw']['dTop'] for r in rr),
        raw_dBottom_min=min(r['raw']['dBottom'] for r in rr), raw_dBottom_max=max(r['raw']['dBottom'] for r in rr),
        raw_dCx_absmax=max(abs(r['raw']['dCx']) for r in rr),
        screen_dTop_absmax=max(abs(r['screen_old']['dTop']) for r in rr),
        screen_dCx_absmax=max(abs(r['screen_old']['dCx']) for r in rr),
        diff_frac_min=min(r['diff_frac'] for r in rr), diff_frac_max=max(r['diff_frac'] for r in rr),
        diff_frac_mean=round(float(np.mean([r['diff_frac'] for r in rr])), 3),
        diff_px_mean=int(np.mean([r['diff_px'] for r in rr])))
    print(cls, summary[cls])

(EV / 'jump_metrics.json').write_text(json.dumps(dict(old_scale=OLD_SCALE, new_scale=NEW_SCALE, per_cell=rows, summary=summary), ensure_ascii=False, indent=1))

# ---------------------------------------------------------------- before/after 2x contact (d0, d2, d6)
D_LIST = [0, 2, 6]
def get(cls, st, src):
    return load(src / f'gm_merc_{cls}_{st}.rgba')

def tile(img, zoom=3):
    return Image.fromarray(img).resize((img.shape[1] * zoom, img.shape[0] * zoom), Image.NEAREST)

def label(draw, xy, text, size=13, fill=(240, 230, 210)):
    try:
        f = ImageFont.truetype(r'C:\Windows\Fonts\msyh.ttc', size)
    except Exception:
        f = ImageFont.load_default()
    draw.text(xy, text, font=f, fill=fill)

def diff_heat(i1, i2, gain=5):
    d = np.abs(i1.astype(np.int16) - i2.astype(np.int16)).max(axis=2)
    m = np.clip(d * gain, 0, 255).astype(np.uint8)
    return np.dstack([m, (m * 0.35).astype(np.uint8), (m * 0.1).astype(np.uint8)])

ZOOM = 3
CW, CH, AX, FY = 128, 118, 66, 102
CELL_W, CELL_H = CW * ZOOM, CH * ZOOM
pad = 8
hdr = 46

# BEFORE sheet: rows classes; cols: d0 bar | d0 bardrink | d0 diff | d2 bar | d2 drink | d2 diff
cols = []
for d in D_LIST:
    cols += [f'd{d} bar(旧)', f'd{d} bardrink(旧)', f'd{d} 像素差×5']
sheet_w = pad + len(cols) * (CELL_W + pad)
sheet_h = hdr + len(CLS) * (CELL_H + pad) + pad
im = Image.new('RGB', (sheet_w, sheet_h), (24, 22, 20))
dr = ImageDraw.Draw(im)
label(dr, (pad, 6), 'BEFORE · MERC-ART-2001 旧绘制 kWorldH=66 · bar↔bardrink 每 650ms 独立两帧（d0/d2/d6）', 15)
for ci, c in enumerate(cols):
    label(dr, (pad + ci * (CELL_W + pad) + 4, 28), c, 11, (200, 190, 170))
for ri, cls in enumerate(CLS):
    sb = get(cls, 'bar', OLD); sd = get(cls, 'bardrink', OLD)
    y = hdr + ri * (CELL_H + pad)
    for di, d in enumerate(D_LIST):
        _, i1 = render(sb, d, OLD_SCALE, shadowW=34, cw=CW, ch=CH, ax=AX, footY=FY)
        _, i2 = render(sd, d, OLD_SCALE, shadowW=34, cw=CW, ch=CH, ax=AX, footY=FY)
        th = diff_heat(i1, i2)
        for k, arr in enumerate([i1, i2, th]):
            x = pad + (di * 3 + k) * (CELL_W + pad)
            im.paste(tile(arr, ZOOM), (x, y))
    label(dr, (pad + 2, y + 2), CN[cls], 14, (255, 220, 120))
im.save(EV / 'before_bar_4class.png')

# AFTER sheet: rows classes; cols: d0 stable | d0 diff(after) | d2 stable | d2 diff | d6 stable | d6 diff
cols2 = []
for d in D_LIST:
    cols2 += [f'd{d} stable(新)', f'd{d} 帧差(新)']
im2 = Image.new('RGB', (pad + len(cols2) * (CELL_W + pad), sheet_h), (24, 22, 20))
dr2 = ImageDraw.Draw(im2)
label(dr2, (pad, 6), 'AFTER · 同固定基底单帧 kWorldH=76 · 全部 bar 相位取同一 gm_merc_<cls>_bar 基底 + 去绿边/锐化', 15)
for ci, c in enumerate(cols2):
    label(dr2, (pad + ci * (CELL_W + pad) + 4, 28), c, 11, (200, 190, 170))
for ri, cls in enumerate(CLS):
    sb = get(cls, 'bar', NEW)
    y = hdr + ri * (CELL_H + pad)
    for di, d in enumerate(D_LIST):
        _, i1 = render(sb, d, NEW_SCALE, shadowW=40, cw=CW, ch=CH, ax=AX, footY=FY)
        th = diff_heat(i1, i1)
        for k, arr in enumerate([i1, th]):
            x = pad + (di * 2 + k) * (CELL_W + pad)
            im2.paste(tile(arr, ZOOM), (x, y))
    label(dr2, (pad + 2, y + 2), CN[cls], 14, (255, 220, 120))
im2.save(EV / 'after_bar_4class.png')

# ---------------------------------------------------------------- loop GIFs (d0)
def gif(cls, mode, path):
    if mode == 'before':
        sb = get(cls, 'bar', OLD); sd = get(cls, 'bardrink', OLD); sc = OLD_SCALE; sw = 34
        seq = [sb, sb, sd, sd]
    else:
        sb = get(cls, 'bar', NEW); seq = [sb]; sc = NEW_SCALE; sw = 40
    frames = []
    for t in range(8):
        sheet = seq[t % len(seq)]
        _, img = render(sheet, 0, sc, shadowW=sw, cw=CW, ch=CH, ax=AX, footY=FY)
        frames.append(tile(img, 4))
    frames[0].save(path, save_all=True, append_images=frames[1:], duration=650, loop=0, optimize=False)

for cls in CLS:
    gif(cls, 'before', EV / f'bar_before_{cls}.gif')
    gif(cls, 'after', EV / f'bar_after_{cls}.gif')

# ---------------------------------------------------------------- scale comparison (native players vs mercs)
# decode default male/female native idle frames from SPR (1:1 pixels as the game draws them)
def parse_spr(fn):
    D = r'D:\BuildTools\batch-hover-client\Char'
    b = open(D + '\\' + fn, 'rb').read(); no = struct.unpack_from('<h', b, 0)[0]; n = no // 8; off = 2 + no * 4
    out = {}
    for d in range(8):
        for j in range(n):
            size = struct.unpack_from('<I', b, off)[0]; off += 4
            if size == 0: out[(d, j)] = None; continue
            xl, yl, ox, oy = struct.unpack_from('<hhhh', b, off); off += 8
            sz = struct.unpack_from('<I', b, off)[0]; off += 4
            out[(d, j)] = (xl, yl, ox, oy, b[off:off + sz]); off += sz
    return out

def decode_spr(w, h, data, unit=2):
    rgb = np.zeros((h, w, 3), dtype=np.uint8); a = np.zeros((h, w), dtype=bool); p = 0; rows = 0
    while p + 2 <= len(data) and rows < h:
        x = 0
        while p + 2 <= len(data) and struct.unpack_from('<H', data, p)[0] != 0xFFFF:
            skip, leng = struct.unpack_from('<HH', data, p); p += 4
            x += skip // unit; n = leng // 2
            for k in range(n):
                if 0 <= x + k < w:
                    v = struct.unpack_from('<H', data, p + 2 * k)[0]
                    rgb[rows, x + k] = (((v >> 11) & 31) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31); a[rows, x + k] = True
            x += n; p += leng
        if p + 2 <= len(data) and struct.unpack_from('<H', data, p)[0] == 0xFFFF: p += 2
        rows += 1
    return rgb, a

def spr_patch(fn, key):
    s = parse_spr(fn); xl, yl, ox, oy, data = s[key]
    rgb, a = decode_spr(xl, yl, data)
    img = np.zeros((yl, xl, 4), dtype=np.uint8); img[..., :3] = rgb; img[..., 3] = a * 255
    return img

male = spr_patch('001000.spr', (0, 1)); female = spr_patch('000000.spr', (0, 1))

# draw mercs at 1:1 on 140x120 tiles, native players 1:1 into the same tile size
def comp_native(img, cw=140, ch=150):
    c = new_canvas(cw, ch); x = (cw - img.shape[1]) // 2; y = 140 - img.shape[0]
    rgba = img.astype(np.float32); a = rgba[..., 3:4] / 255.0
    # composite exact 888 source over 565 background (native sprite path uses 565 blit)
    yy, xx = np.where(rgba[..., 3] > 0)
    for y0, x0 in zip(yy, xx):
        dr, dg, db = from565(int(c[y + y0, x + x0]))
        al = rgba[y0, x0, 3] / 255.0
        rr = int(rgba[y0, x0, 0] * al + dr * (1 - al)); gg = int(rgba[y0, x0, 1] * al + dg * (1 - al)); bb = int(rgba[y0, x0, 2] * al + db * (1 - al))
        c[y + y0, x + x0] = to565(rr, gg, bb)
    return to_rgb(c)

tiles = []
for name, img in [('默认男玩家 1:1 (66px)', male), ('默认女玩家 1:1 (65px)', female)]:
    tiles.append((name, comp_native(img)))
for cls in CLS:
    for tag, src, sc, sw in [('旧 idle', OLD, OLD_SCALE, 26), ('新 idle', NEW, NEW_SCALE, 30),
                             ('旧 bar', OLD, OLD_SCALE, 34), ('新 bar', NEW, NEW_SCALE, 40)]:
        st = 'bar' if 'bar' in tag else 'idle'
        _, img = render(get(cls, st, src), 0, sc, shadowW=sw, cw=140, ch=150, ax=70, footY=140)
        tiles.append((f'{CN[cls]} {tag}', img))

Z = 2
cols_per_row = 6
TW, TH = 140 * Z, 150 * Z
gpad = 8; THdr = 34
rows_n = (len(tiles) + cols_per_row - 1) // cols_per_row
gal = Image.new('RGB', (gpad + cols_per_row * (TW + gpad), THdr + rows_n * (TH + 22 + gpad)), (24, 22, 20))
gd = ImageDraw.Draw(gal)
label(gd, (gpad, 6), 'SCALE · 默认男/女玩家(1:1, 66/65px) vs 四职业 idle/bar 旧(66px) → 新(76px)，同锚点/同影', 13)
for i, (name, img) in enumerate(tiles):
    r, c = divmod(i, cols_per_row)
    x = gpad + c * (TW + gpad); y = THdr + r * (TH + 22 + gpad)
    gal.paste(tile(img, Z), (x, y))
    label(gd, (x + 2, y + TH + 2), name, 11, (230, 220, 200))
gal.save(EV / 'scale_default_vs_merc.png')

# d0 bar frames at 1:1 (for pixel-accurate report)
for cls in CLS:
    _, oldb = render(get(cls, 'bar', OLD), 0, OLD_SCALE, shadowW=34, cw=128, ch=118, ax=66, footY=102)
    _, oldd = render(get(cls, 'bardrink', OLD), 0, OLD_SCALE, shadowW=34, cw=128, ch=118, ax=66, footY=102)
    _, newb = render(get(cls, 'bar', NEW), 0, NEW_SCALE, shadowW=40, cw=128, ch=118, ax=66, footY=102)
    Image.fromarray(oldb).resize((128 * 4, 118 * 4), Image.NEAREST).save(EV / f'frame_{cls}_old_bar.png')
    Image.fromarray(oldd).resize((128 * 4, 118 * 4), Image.NEAREST).save(EV / f'frame_{cls}_old_bardrink.png')
    Image.fromarray(newb).resize((128 * 4, 118 * 4), Image.NEAREST).save(EV / f'frame_{cls}_new_stable.png')

print('written', sorted(p.name for p in EV.glob('*') if p.suffix in ('.png', '.gif', '.json')))
