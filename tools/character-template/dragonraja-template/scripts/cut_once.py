"""Cut the ONE-SHOT gender-template repaint (seeds/<cls>_once.png, 1024x1024, 8 cols x 6 rows)
into the client raw sheets, plus deterministic idle/bar animation frames, and 2001 bust cards.

Pipeline (all deterministic, NO per-direction generation):
  seed 1024x1024 (8 dirs x 6 rows: idle, walk, battle, attack1, attack2, bar)
    -> chroma key green -> per-cell alpha -> foot anchor (bottom thick-columns midpoint, bottom row)
    -> ONE shared per-class scale (idle d0 bbox height -> 250 px) applied to every standing row
       (bar row: same body scale * BAR_BOOST=1.10 to compensate the model shrinking the seated
        figure to fit the stool; verified by head/shoulder silhouette metrics)
    -> 768x768 raw RGBA (4x2 cells 192x384, anchor 96,362)
  idle1/idle2/idle3 = deterministic breathing warp of idle: rows below knee identical, upper body
       lifted 2/4/2 raw px (feet, anchor, shadow unchanged).
  bar2 = deterministic breathing warp of bar: rows below hip identical (stool/seat/feet frozen),
       upper body lifted 4 raw px.
  bust = 2001 key-art pretty-realism bust card 168x196 (from merc-art-2001-assets/out idle d0),
       independent of the in-world sprite (user point 4).
"""
import json, hashlib, pathlib, sys, shutil
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = pathlib.Path(r"D:\BuildTools\merc-art-template-assets")
SEED = ROOT / "seeds"
OUT = ROOT / "out"; OUT.mkdir(parents=True, exist_ok=True)
EV = ROOT / "evidence"; EV.mkdir(parents=True, exist_ok=True)
BASE = ROOT / "baseline"
RAW2001 = pathlib.Path(r"D:\BuildTools\merc-art-2001-assets\out")

SHEET = 768; CELL_W = 192; CELL_H = 384; ANCHOR_X = 96; ANCHOR_Y = 362
TARGET_H = 250.0
BAR_BOOST = 1.07
IDLE_WARP = [3, 6, 3]          # idle1, idle2, idle3 lift in raw px
IDLE_KNEE_Y = 287              # rows >= knee are byte-identical (feet/legs)
BAR_WARP = 5                   # bar2 lift in raw px
BAR_HIP_Y = 270                # rows >= hip are byte-identical (stool/seat/legs/boots)
CLASSES = ["warrior", "mage", "priest", "rogue"]
ROWS = [("idle", 0), ("walk", 1), ("battle", 2), ("attack1", 3), ("attack2", 4), ("bar", 5)]
BUST_BG = {1: (32, 27, 27), 2: (25, 29, 29), 3: (35, 36, 29), 4: (29, 24, 21)}
BUST_ACC = {1: (176, 62, 44), 2: (68, 158, 190), 3: (212, 184, 120), 4: (208, 116, 50)}


def sha(b):
    return hashlib.sha256(b).hexdigest()


def key_green(img):
    arr = np.asarray(img.convert("RGB")).astype(np.float32)
    r, g, b = arr[..., 0], arr[..., 1], arr[..., 2]
    maxrb = np.maximum(r, b)
    chroma = g - maxrb
    alpha = (np.clip((62.0 - chroma) / 34.0, 0.0, 1.0) * 255.0).astype(np.uint8)
    rgb = arr.copy()
    spill = chroma > 16
    rgb[..., 1] = np.where(spill, maxrb + np.minimum(chroma, 10.0), rgb[..., 1])
    return np.dstack([np.clip(rgb, 0, 255).astype(np.uint8), alpha])


def despill(rgb):
    r, g, b = rgb[..., 0].astype(np.float32), rgb[..., 1].astype(np.float32), rgb[..., 2].astype(np.float32)
    mx = np.maximum(r, b)
    over = g - mx
    rgb = rgb.copy()
    rgb[..., 1] = np.where(over > 0, np.clip(mx + np.minimum(over, 3.0), 0, 255), g).astype(np.uint8)
    return rgb


def resize_rgba_premult(rgba, w, h):
    arr = rgba.astype(np.float32)
    a = arr[..., 3:4] / 255.0
    pre = np.concatenate([arr[..., :3] * a, arr[..., 3:4]], axis=2)
    im = Image.fromarray(np.clip(pre, 0, 255).astype(np.uint8), "RGBA").resize((max(1, w), max(1, h)), Image.LANCZOS)
    out = np.asarray(im).astype(np.float32)
    aa = np.clip(out[..., 3:4], 1e-3, 255.0)
    rgb = np.where(out[..., 3:4] > 0, out[..., :3] * (255.0 / aa), 0)
    return np.dstack([np.clip(rgb, 0, 255), out[..., 3:4]]).astype(np.uint8)


def _runs(cols, gap=3):
    if len(cols) == 0:
        return []
    rr = [[int(cols[0]), int(cols[0])]]
    for c in cols[1:]:
        c = int(c)
        if c - rr[-1][1] <= gap + 1:
            rr[-1][1] = c
        else:
            rr.append([c, c])
    return rr


def foot_anchor(cell):
    """Same rule as merc-art-iso / merc-art-scale (foot centre = thick-column midpoint of bottom 60 rows,
    bottom = lowest row with >= 8 opaque px).  For bar cells the thick columns are the stool legs."""
    a = cell[..., 3].astype(np.int32)
    ys, xs = np.nonzero(a > 24)
    if len(xs) == 0:
        return None
    bbox = [int(xs.min()), int(ys.min()), int(xs.max()) + 1, int(ys.max()) + 1]
    cnt = (a > 64).sum(axis=1)
    rows = np.nonzero(cnt >= 8)[0]
    bottom = int(rows.max()) + 1 if len(rows) else bbox[3]
    band_top = max(bbox[1], bottom - 60)
    band = a[band_top:bottom] > 64
    colcnt = band.sum(axis=0)
    thick = np.nonzero(colcnt >= 3)[0]
    rr = _runs(thick, gap=3)
    keep = []
    if rr:
        masses = [int(colcnt[x0:x1 + 1].sum()) for x0, x1 in rr]
        mmax = max(masses)
        keep = [r for r, m in zip(rr, masses) if m >= 0.22 * mmax]
    if keep:
        fx0 = min(r[0] for r in keep); fx1 = max(r[1] for r in keep)
        footCx = (float(fx0) + float(fx1) + 1.0) / 2.0
    else:
        bx = np.nonzero(band.any(axis=0))[0]
        footCx = (float(bx.min()) + float(bx.max()) + 1.0) / 2.0 if len(bx) else (bbox[0] + bbox[2]) / 2.0
    return {"bbox": bbox, "bottom": bottom, "footCx": footCx, "h": bottom - bbox[1], "bboxH": bbox[3] - bbox[1]}


def mass_anchor(cell, frac=0.25):
    """Robust ground-contact anchor: alpha-weighted centroid x of the lowest `frac` of the figure's
    opaque bbox, plus bbox bottom.  Unlike the old 'thick runs in bottom 60 rows' rule it is smooth and
    stable under upscaling, and for every pose it is the centre of the lower-body/feet (or stool legs
    for bar) mass.  The raw cell contract is: this centroid x == 96, lowest opaque row == 361 (bottom
    anchor 362)."""
    a = cell[..., 3].astype(np.float64)
    ys, xs = np.nonzero(a > 24)
    if len(xs) == 0:
        return None
    top, bot = int(ys.min()), int(ys.max()) + 1
    H = bot - top
    band = a[max(top, bot - max(1, int(round(H * frac)))):bot]
    cols = band.sum(axis=0)
    xs2 = np.arange(len(cols), dtype=np.float64)
    cx = float((cols * xs2).sum() / max(cols.sum(), 1e-9))
    return cx, bot


def place_cell(cell, scale, allow_clip=0, anchor_mode="mass", max_width=0):
    """Place a keyed cell into the 192x384 raw cell so that the lower-body mass centroid sits at
    x=96 and the lowest opaque row at y=361 (bottom anchor 362), using the shared per-class scale.
    idle/walk/bar: never clip; if the anchor would push the figure past a side, px is clamped to the
    cell (anchor then moves <= ~9 raw px = 2.7 screen px; recorded as anchorErr).
    battle/attack1/attack2: wide action poses may let the WEAPON TIP clip the cell side by up to
    `allow_clip` columns (recorded; same convention as the old attack2 allowance); if more, that cell's
    scale is shrunk slightly."""
    s = foot_anchor(cell)
    x0, y0, x1, y1 = s["bbox"]
    ma = mass_anchor(cell)
    cx, bt = ma[0], ma[1]
    if anchor_mode == "bbox":
        cx = (x0 + x1) / 2.0    # bar: centre the full silhouette (incl. stool) so the +/-24px click window fits
    sc = scale; shrunk = False
    for _ in range(24):
        tw = max(1, int(round((x1 - x0) * sc))); th = max(1, int(round((y1 - y0) * sc)))
        px = int(round(ANCHOR_X - (cx - x0) * sc))
        py = int(round(361 - ((bt - 1) - y0) * sc))
        ovL = max(0, -px); ovR = max(0, px + tw - CELL_W); ovT = max(0, -py); ovB = max(0, py + th - CELL_H)
        if allow_clip == 0:
            # 2 px transparent margin on both sides -> not even a soft edge touches the raw border
            if anchor_mode == "bbox" and max_width and tw > max_width:
                sc *= 0.985; shrunk = True; continue   # bar: keep full silhouette within +/-24 px click window (152 raw = 46.2px)
            if ovT == 0 and ovB == 0 and px >= 2 and px + tw <= CELL_W - 2:
                break
        elif ovT == 0 and ovB == 0 and ovL + ovR <= allow_clip:
            break
        sc *= 0.985; shrunk = True
    crop = cell[y0:y1, x0:x1]
    rs = resize_rgba_premult(crop, tw, th)

    def compose(px_, py_):
        o = np.zeros((CELL_H, CELL_W, 4), dtype=np.uint8)
        dx0_, dy0_ = max(0, -px_), max(0, -py_)
        dx1_, dy1_ = min(tw, CELL_W - px_), min(th, CELL_H - py_)
        if dx1_ > dx0_ and dy1_ > dy0_:
            o[py_ + dy0_:py_ + dy1_, px_ + dx0_:px_ + dx1_] = rs[dy0_:dy1_, dx0_:dx1_]
        return o

    # refine on the FINAL raw cell: LANCZOS soft edges change the lowest-row / centroid slightly,
    # so measure mass_anchor + foot_anchor(bottom) on the composed cell and shift until
    # centroid == 96 and bottom == 362 (clamped for idle/walk/bar so nothing is cut).
    def clamp_pos(px_, py_):
        py_ = max(0, min(py_, max(0, CELL_H - th)))
        if allow_clip == 0:
            px_ = max(2, min(px_, max(2, CELL_W - tw - 2)))
        else:
            lo = -allow_clip; hi = CELL_W - tw + allow_clip
            if tw > CELL_W + allow_clip:
                lo = hi = (CELL_W - tw) // 2
            px_ = max(lo, min(px_, hi))
            if max(0, -px_) + max(0, px_ + tw - CELL_W) > allow_clip:
                px_ = max(0, min(px_, CELL_W - tw)) if tw <= CELL_W else (CELL_W - tw) // 2
        return px_, py_

    px, py = clamp_pos(px, py)
    out = compose(px, py)
    best = (1e9, px, py, out)
    for _ in range(8):
        fa_ = foot_anchor(out)
        if fa_ is None:
            break
        if anchor_mode == "bbox":
            ax_ = (fa_["bbox"][0] + fa_["bbox"][2]) / 2.0
        else:
            ma_ = mass_anchor(out)
            if ma_ is None:
                break
            ax_ = ma_[0]
        ex = ANCHOR_X - ax_; ey = ANCHOR_Y - fa_["bottom"]
        score = abs(ex) + 2.0 * abs(ey)
        if score < best[0]:
            best = (score, px, py, out)
        if abs(ex) < 0.51 and ey == 0:
            break
        npx, npy = clamp_pos(px + int(round(ex)), py + int(round(ey)))
        if npx == px and npy == py:
            break
        px, py = npx, npy; out = compose(px, py)
    _, px, py, out = best
    return out, {"scale": sc, "shrunk": shrunk, "bbox": s["bbox"], "clipL": max(0, -px), "clipR": max(0, px + tw - CELL_W),
                 "placed": [px, py, tw, th]}


def warp_lift(cell, peak, yk, top_y=150):
    """Deterministic breathing warp: output row y samples input row y + d(y), where d(y)=0 for
    y>=yk and smoothly rises to `peak` at the head (constant above the head).  Rows y>=yk are copied
    byte-for-byte.  Bilinear (premultiplied) in y; x unchanged (so body axis / feet / shadow fixed)."""
    h, w = cell.shape[:2]
    out = cell.copy()
    ys = np.arange(h, dtype=np.float32)
    t = np.clip((yk - ys) / float(yk - top_y), 0.0, 1.0)   # 0 at fold line yk -> 1 at y<=top_y (full lift from there up)
    d = peak * t * t * (3 - 2 * t)                       # smoothstep
    src_y = np.clip(ys + d, 0, h - 1.001)
    y0 = np.floor(src_y).astype(np.int32); fy = (src_y - y0)[:, None, None]
    y1 = np.minimum(y0 + 1, h - 1)
    arr = cell.astype(np.float32)
    a0 = arr[y0, :, 3:4] / 255.0; a1 = arr[y1, :, 3:4] / 255.0
    c0 = arr[y0, :, :3] * a0; c1 = arr[y1, :, :3] * a1
    a = a0 * (1 - fy) + a1 * fy
    c = (c0 * (1 - fy) + c1 * fy)
    rgb = np.where(a > 1e-4, c / np.maximum(a, 1e-4), 0.0)
    res = np.zeros_like(arr)
    res[..., :3] = np.clip(rgb, 0, 255); res[..., 3:4] = np.clip(a * 255.0, 0, 255)
    res = res.astype(np.uint8)
    res[yk:] = cell[yk:]          # byte-identical below the fold line
    return res


def make_2001_bust(cls_idx, cls, w=168, h=196):
    """Bake the class-window 168x196 bust card from the 2001 pretty-realism idle d0 (task-132 art).
    Independent of the in-world sprite (user point 4: portrait should follow the 2001 setting)."""
    src = RAW2001 / f"gm_merc_{cls}_idle.rgba"
    raw = np.frombuffer(src.read_bytes(), dtype=np.uint8).reshape(768, 768, 4)
    cell = raw[0:384, 0:192]
    bg, acc = BUST_BG[cls_idx], BUST_ACC[cls_idx]
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    ty = yy / (h - 1.0); tx = xx / (w - 1.0)
    d = (tx - 0.5) ** 2 * 2.2 + (ty - 0.62) ** 2 * 1.7
    g = np.clip(1.0 - d, 0.0, 1.0) ** 2
    card = np.zeros((h, w, 3), dtype=np.float32)
    for k in range(3):
        card[..., k] = bg[k] * (0.72 + 0.28 * ty) + acc[k] * 0.30 * g
    card = np.clip(card, 0, 255)
    img = Image.fromarray(card.astype(np.uint8), "RGB").convert("RGBA")
    a = cell[..., 3]
    rows = np.nonzero((a > 64).any(axis=1))[0]
    top = int(rows.min()) if len(rows) else 384 - 250
    sx0, sx1 = 96 - 60, 96 + 60
    sy0 = max(0, top - 8); sy1 = min(384, sy0 + 120)
    inset = 10; bw = 2
    availW = w - 2 * inset; availH = h - 2 * inset
    s = min(availH / float(sy1 - sy0), availW / float(sx1 - sx0))
    crop = Image.fromarray(cell[sy0:sy1, sx0:sx1], "RGBA")
    tw, th = max(1, int(round((sx1 - sx0) * s))), max(1, int(round((sy1 - sy0) * s)))
    crop = crop.resize((tw, th), Image.LANCZOS)
    dx = int(round(w / 2.0 - tw * 0.5)); dy = int(round(h - inset + 2 - th))
    layer = Image.new("RGBA", (w, h), (0, 0, 0, 0)); layer.alpha_composite(crop, (max(bw, dx), max(bw, dy)))
    img = Image.alpha_composite(img, layer)
    pix = np.asarray(img).copy()
    # border drawn on top
    for k in range(bw):
        pix[k, k:w - k, :3] = (146, 110, 58); pix[h - 1 - k, k:w - k, :3] = (74, 54, 30)
        pix[k:h - k, k, :3] = (146, 110, 58); pix[k:h - k, w - 1 - k, :3] = (146, 110, 58)
    pix[..., 3] = 255
    return pix.astype(np.uint8)


def body_metrics(cell):
    """Signature silhouette metrics used for stand/sit same-scale + 8-dir consistency checks.
    head_w = max row width in top 22% of figure; shoulder_w = max row width in 14%..48%;
    head_h = rows until width first reaches 1.55x head_w (hairline/shoulder start); h = bbox height."""
    a = cell[..., 3] > 64
    ys, xs = np.nonzero(a)
    if len(xs) == 0:
        return None
    top, bot = int(ys.min()), int(ys.max())
    hh = bot - top + 1
    ws = np.array([int(a[y].sum()) for y in range(top, bot + 1)], dtype=np.float32)
    sm = np.convolve(ws, np.ones(3) / 3.0, "same")
    r22 = max(4, int(round(hh * 0.22)))
    head_w = float(ws[:r22].max())
    r14 = int(round(hh * 0.14)); r48 = int(round(hh * 0.48))
    shoulder_w = float(ws[r14:r48].max())
    sh_start = None
    for i in range(2, min(hh, int(hh * 0.55))):
        if sm[i] >= max(1.55 * head_w, head_w + 8):
            sh_start = i; break
    head_h = int(sh_start) if sh_start is not None else int(round(hh * 0.22))
    return {"top": top, "bottom": bot, "h": int(hh), "head_w": round(head_w, 1), "shoulder_w": round(shoulder_w, 1),
            "head_h": head_h}


def enhance(rgba):
    """Light RGB-only polish (alpha untouched): soft unsharp + saturation +6%, despill green."""
    rgb = rgba[..., :3].astype(np.float32)
    a = rgba[..., 3:4].astype(np.float32) / 255.0
    # alpha-weighted (premultiplied) blur so transparent black never bleeds into edge RGB
    pm = rgb * a
    im = Image.fromarray(np.clip(pm, 0, 255).astype(np.uint8), "RGB")
    ab = np.asarray(Image.fromarray(np.clip(a[..., 0] * 255.0, 0, 255).astype(np.uint8), "L").filter(ImageFilter.GaussianBlur(1.2))).astype(np.float32)[..., None] / 255.0
    blur = np.asarray(im.filter(ImageFilter.GaussianBlur(1.2))).astype(np.float32) / np.maximum(ab, 1e-3)
    rgb = np.where(a > 0.02, rgb + 0.55 * (rgb - blur), rgb)
    luma = (0.299 * rgb[..., 0:1] + 0.587 * rgb[..., 1:2] + 0.114 * rgb[..., 2:3])
    rgb = luma + 1.06 * (rgb - luma)
    rgb = np.clip(rgb, 0, 255).astype(np.uint8)
    rgb = despill(rgb)
    return np.dstack([rgb, rgba[..., 3]]).astype(np.uint8)


def finish_sheet(cells_by_dir, states_order, do_enhance=True):
    """cells_by_dir: list[8] of 192x384 RGBA; states_order: list of 8 state indices in order."""
    # single 768x768 sheet: row order = state, col = dir -> we place each state as its own sheet
    raise NotImplementedError


def main():
    meta = {"classes": {}, "constants": {"anchor": [ANCHOR_X, ANCHOR_Y], "target_body_h": TARGET_H,
            "bar_boost": BAR_BOOST, "idle_warp": IDLE_WARP, "idle_knee_y": IDLE_KNEE_Y,
            "bar_warp": BAR_WARP, "bar_hip_y": BAR_HIP_Y}}
    all_ok = True
    for ci, cls in enumerate(CLASSES, start=1):
        seed_path = SEED / f"{cls}_once.png"
        img = Image.open(seed_path)
        keyed = key_green(img)
        assert keyed.shape[:2] == (1024, 1024), keyed.shape
        cells = {}
        for state, r in ROWS:
            for d in range(8):
                c = keyed[r * 170:(r + 1) * 170, d * 128:(d + 1) * 128].copy()
                c[..., :3] = despill(c[..., :3])
                cells[(state, d)] = c
        # shared per-class scale from idle d0 bbox height -> 250 raw
        fa0 = foot_anchor(cells[("idle", 0)])
        scale = TARGET_H / float(fa0["bboxH"])
        scale_bar = scale * BAR_BOOST
        cm = {"seed": str(seed_path), "seed_sha256": sha(seed_path.read_bytes()), "scale": round(scale, 5),
              "scale_bar": round(scale_bar, 5), "states": {}, "bust": {}}
        raws = {}
        for state, _ in ROWS:
            sheet = np.zeros((768, 768, 4), dtype=np.uint8)
            sm = {"scale": scale_bar if state == "bar" else scale, "dirs": []}
            clip_budget = {"idle": 0, "walk": 0, "bar": 0, "battle": 60, "attack1": 60, "attack2": 60}[state]
            for d in range(8):
                cell, info = place_cell(cells[(state, d)], sm["scale"], allow_clip=clip_budget,
                                                        anchor_mode=("bbox" if state == "bar" else "mass"),
                                                        max_width=(152 if state == "bar" else 0))
                sheet[(d // 4) * 384:(d // 4) * 384 + 384, (d % 4) * 192:(d % 4) * 192 + 192] = cell
                fa = foot_anchor(cell); ma = mass_anchor(cell)
                al = cell[..., 3] > 24
                bboxCx = (fa["bbox"][0] + fa["bbox"][2]) / 2.0
                anchor_used = bboxCx if state == "bar" else ma[0]
                sm["dirs"].append({"d": d, "place_scale": round(info["scale"], 4), "shrunk": info["shrunk"],
                                   "footCx": round(ma[0], 2), "bboxCx": round(bboxCx, 2),
                                   "anchorErr": round(anchor_used - ANCHOR_X, 2),
                                   "bottom": fa["bottom"], "bboxH": fa["bboxH"],
                                   "bbox": fa["bbox"],
                                   "edgeL": int(al[:, 0].sum()), "edgeR": int(al[:, -1].sum()),
                                   "edgeT": int(al[0].sum()), "edgeB": int(al[-1].sum()),
                                   "clipCols": [info["clipL"], info["clipR"]]})
            sheet = enhance(sheet)
            raws[state] = sheet
            (OUT / f"gm_merc_{cls}_{state}.rgba").write_bytes(sheet.tobytes())
            cm["states"][state] = sm
        # ---- idle animation frames (warp of the FINAL idle raw, rows>=knee untouched) ----
        idle = raws["idle"]
        for k, peak in enumerate(IDLE_WARP, start=1):
            warped = np.zeros_like(idle)
            for d in range(8):
                c = idle[(d // 4) * 384:(d // 4) * 384 + 384, (d % 4) * 192:(d % 4) * 192 + 192]
                warped[(d // 4) * 384:(d // 4) * 384 + 384, (d % 4) * 192:(d % 4) * 192 + 192] = warp_lift(c, peak, IDLE_KNEE_Y, 150)
            (OUT / f"gm_merc_{cls}_idle{k}.rgba").write_bytes(warped.tobytes())
        # ---- bar animation frame 2 (warp of the FINAL bar raw, rows>=hip untouched = stool/seat/feet frozen) ----
        bar = raws["bar"]
        bar2 = np.zeros_like(bar)
        for d in range(8):
            c = bar[(d // 4) * 384:(d // 4) * 384 + 384, (d % 4) * 192:(d % 4) * 192 + 192]
            bar2[(d // 4) * 384:(d // 4) * 384 + 384, (d % 4) * 192:(d % 4) * 192 + 192] = warp_lift(c, BAR_WARP, BAR_HIP_Y, 200)
        (OUT / f"gm_merc_{cls}_bar2.rgba").write_bytes(bar2.tobytes())
        # legacy bardrink raw kept byte-identical to bar (no independent frames, never an alternate drawing)
        (OUT / f"gm_merc_{cls}_bardrink.rgba").write_bytes(bar.tobytes())
        # ---- 2001 bust ----
        bust = make_2001_bust(ci, cls)
        (OUT / f"gm_merc_{cls}_bust.rgba").write_bytes(bust.tobytes())
        Image.fromarray(bust[..., :3], "RGB").save(EV / f"bust_{cls}_168x196.png")
        cm["bust"] = {"path": f"gm_merc_{cls}_bust.rgba", "size": [168, 196], "src": str(RAW2001 / f"gm_merc_{cls}_idle.rgba"),
                      "sha256": sha((OUT / f"gm_merc_{cls}_bust.rgba").read_bytes())}
        # ---- metrics ----
        for state in ["idle", "bar"]:
            mets = {}
            for d in range(8):
                c = raws[state][(d // 4) * 384:(d // 4) * 384 + 384, (d % 4) * 192:(d % 4) * 192 + 192]
                mets[str(d)] = body_metrics(c)
            cm["states"][state]["body"] = mets
        meta["classes"][cls] = cm
        print(f"[{cls}] scale={scale:.4f} scaleBar={scale_bar:.4f} -> 13 raw written; idle bboxH d0={cm['states']['idle']['dirs'][0]['bboxH']} bar d0={cm['states']['bar']['dirs'][0]['bboxH']}", flush=True)
    (ROOT / "compose_meta.json").write_text(json.dumps(meta, indent=1), encoding="utf-8")
    print("DONE")


if __name__ == "__main__":
    main()
