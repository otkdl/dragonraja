"""Build the DragonRaja gender body-template mosaics from the game's DEFAULT base body sprites.

Source (READ-ONLY): D:\\DragonRajaClient\\Char
  001000.spr = native male base body (素体, 8 dirs x 75 frames, RGB565 RLE)
  000000.spr = native female base body
Frame indices come from the game's own animation tables
  D:\\DragonRajaClient\\char\\001AniTable.bin (male) / 000AniTable.bin (female):
  idle = 1,2,3 (4x each, 16 ticks); walk = 4..9; battle = 16,17,18;
  attack1 (ONESWORD1) = 19,21,22; attack2 (ONESWORD2/round) = 24,25,26;
  sit (SITDOWN) = 56.
Outputs:
  templates/base_{male,female}_mosaic_full.png   labelled reference mosaic (8 dirs x 16 frames)
  templates/base_{male,female}_repaint_8x6.png    clean 1k (1024x1024) one-shot repaint template:
      8 columns = d0..d7, 6 rows = idle / walk / battle / attack1 / attack2 / bar,
      one common native scale + common ground baseline, pure chroma green #00FF00, no text/grid.
  templates/base_{male,female}_repaint.json       frame map / geometry / hashes
"""
import struct, json, hashlib, pathlib, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

SRC = pathlib.Path(r"D:\DragonRajaClient\Char")
ROOT = pathlib.Path(r"D:\BuildTools\merc-art-template-assets")
TPL = ROOT / "templates"; TPL.mkdir(parents=True, exist_ok=True)
EV = ROOT / "evidence"; EV.mkdir(parents=True, exist_ok=True)

# rows used in the one-shot repaint template (order = prompt order)
ROWS = [("idle", 1), ("walk", 6), ("battle", 17), ("attack1", 19), ("attack2", 24), ("bar", 56)]
# full reference mosaic: idle 3-frame loop, walk 4..9, battle 16..18, attack1 19/21/22, attack2 24/25/26, sit 56
FULL = ([("idle", 1), ("idle", 2), ("idle", 3)] + [("walk", j) for j in range(4, 10)] +
        [("battle", 16), ("battle", 17), ("battle", 18)] +
        [("attack1", 19), ("attack1", 21), ("attack1", 22)] +
        [("attack2", 23), ("attack2", 24), ("attack2", 25), ("attack2", 26), ("bar", 56)])

CELL_W, CELL_H = 128, 170
COLS = 8


def parse(fn):
    b = (SRC / fn).read_bytes()
    no = struct.unpack_from("<h", b, 0)[0]
    n = no // 8
    off = 2 + no * 4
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


def decode(w, h, data):
    rgb = np.zeros((h, w, 3), dtype=np.uint8); a = np.zeros((h, w), dtype=bool)
    p = 0; rows = 0
    while p + 2 <= len(data) and rows < h:
        x = 0
        while p + 2 <= len(data) and struct.unpack_from("<H", data, p)[0] != 0xFFFF:
            skip, leng = struct.unpack_from("<HH", data, p); p += 4
            x += skip // 2; n = leng // 2
            for k in range(n):
                if p + 2 * k + 2 <= len(data) and 0 <= x + k < w:
                    v = struct.unpack_from("<H", data, p + 2 * k)[0]
                    rgb[rows, x + k] = (((v >> 11) & 31) * 255 // 31,
                                        ((v >> 5) & 63) * 255 // 63,
                                        (v & 31) * 255 // 31)
                    a[rows, x + k] = True
            x += n; p += leng
        if p + 2 <= len(data) and struct.unpack_from("<H", data, p)[0] == 0xFFFF:
            p += 2
        rows += 1
    return rgb, a


def frame_rgba(sp, d, j):
    xl, yl, ox, oy, data = sp[(d, j)]
    rgb, a = decode(xl, yl, data)
    ys, xs = np.where(a)
    x0, x1, y0, y1 = int(xs.min()), int(xs.max()) + 1, int(ys.min()), int(ys.max()) + 1
    # crop to opaque bbox, return RGB + alpha + native bbox
    return rgb[y0:y1, x0:x1], a[y0:y1, x0:x1], (x0, y0, x1, y1, xl, yl, ox, oy)


def build(sex, fn):
    sp, n = parse(fn)
    assert n >= 75, (fn, n)
    # ---- common scale: fit the TALLEST selected frame into 150px; same s for every row/dir ----
    maxh = 0
    for _, j in ROWS:
        for d in range(8):
            _, a, _ = frame_rgba(sp, d, j)
            maxh = max(maxh, a.shape[0])
    s = 150.0 / maxh
    W = COLS * CELL_W; H = len(ROWS) * CELL_H
    sheet = np.zeros((H, W, 3), dtype=np.uint8); sheet[:] = (0, 255, 0)
    geom = []
    for r, (state, j) in enumerate(ROWS):
        for d in range(8):
            rgb, a, (x0, y0, x1, y1, xl, yl, ox, oy) = frame_rgba(sp, d, j)
            h, w = a.shape
            tw, th = max(1, int(round(w * s))), max(1, int(round(h * s)))
            im = Image.fromarray(np.dstack([rgb, (a * 255).astype(np.uint8)]), "RGBA").resize((tw, th), Image.LANCZOS)
            arr = np.asarray(im).astype(np.float32)
            # composite over pure green
            al = arr[..., 3:4] / 255.0
            dst = arr[..., :3] * al + np.array([0, 255, 0], dtype=np.float32) * (1 - al)
            cx = d * CELL_W + CELL_W // 2
            base = r * CELL_H + 160          # common ground baseline inside each cell
            px = cx - tw // 2
            py = base - th
            assert py >= r * CELL_H and px >= d * CELL_W and px + tw <= (d + 1) * CELL_W, (state, d, px, py, tw, th)
            sheet[py:py + th, px:px + tw] = np.clip(dst + 0.5, 0, 255).astype(np.uint8)
            geom.append({"state": state, "frame": j, "dir": d, "cell": [d * CELL_W, r * CELL_H, CELL_W, CELL_H],
                         "bbox": [int(px), int(py), tw, th], "native_bbox": [x0, y0, x1, y1]})
    out = TPL / f"base_{sex}_repaint_8x6.png"
    Image.fromarray(sheet, "RGB").save(out)
    meta = {"sex": sex, "source_spr": fn, "frames_per_dir": n, "rows": ROWS, "cols": COLS,
            "cell": [CELL_W, CELL_H], "size": [W, H], "scale": s, "baseline_y_in_cell": 160,
            "center_x_in_cell": CELL_W // 2, "native_max_body_h": maxh,
            "sha256": hashlib.sha256(out.read_bytes()).hexdigest(), "geom": geom}
    (TPL / f"base_{sex}_repaint.json").write_text(json.dumps(meta, indent=1), encoding="utf-8")

    # ---- labelled full reference mosaic (8 dirs x 16 frames) ----
    cw, ch2 = 96, 128
    full = Image.new("RGB", (COLS * cw, len(FULL) * ch2 + 22), (34, 38, 44))
    dr = ImageDraw.Draw(full)
    try:
        font = ImageFont.truetype(r"C:\Windows\Fonts\msyh.ttc", 11)
    except Exception:
        font = ImageFont.load_default()
    full_s = 108.0 / maxh
    for r, (state, j) in enumerate(FULL):
        for d in range(8):
            rgb, a, _ = frame_rgba(sp, d, j)
            h, w = a.shape
            tw, th = max(1, int(round(w * full_s))), max(1, int(round(h * full_s)))
            im = Image.fromarray(np.dstack([rgb, (a * 255).astype(np.uint8)]), "RGBA").resize((tw, th), Image.LANCZOS)
            px = d * cw + cw // 2 - tw // 2; py = 22 + r * ch2 + 120 - th
            full.paste(im, (px, py), im)
        dr.text((3, 22 + r * ch2 + 3), f"{state} j{j}", fill=(255, 232, 150), font=font)
    for d in range(8):
        dr.text((d * cw + cw // 2 - 14, 4), f"d{d}", fill=(255, 232, 150), font=font)
    full.save(TPL / f"base_{sex}_mosaic_full.png")
    print(f"[{sex}] maxh={maxh} scale={s:.4f} -> {out} {W}x{H} sha={meta['sha256'][:12]}")
    return meta


if __name__ == "__main__":
    for sex, fn in [("male", "001000.spr"), ("female", "000000.spr")]:
        build(sex, fn)
