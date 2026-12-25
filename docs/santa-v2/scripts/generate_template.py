#!/usr/bin/env python3
"""character-template-generation :: deterministic 8-dir x 6-state generator (v2)

Reusable, one-shot pipeline for a 768x768 RGBA sheet family:
  input : 8-direction idle/walk/walkB sheets (4 cols x 2 rows, 192x384 cells)
  action: rebuild battle / attack1 / attack2 for ALL 8 directions from the SAME
          per-direction idle body pixels, with:
            * stance/pose transform (lean at ankles + optional crouch) that never
              moves the boots -> foot center stays at the idle cell coordinate;
            * candy-cane weapon drawn in the character palette, gripped exactly at
              the weapon glove (transformed with the body), layered so it never
              covers the face (behind head while raised / in front while sweeping);
            * the glove is re-composited over the grip so the hand visibly holds it.
  output: new battle/attack1/attack2 raw RGBA (+ copies of untouched states) and
          meta.json (grip, anchor, bbox, pose per dir) consumed by verify + client.

Run:
  python generate_template.py --config templates/santa.json
  python generate_template.py --config templates/santa.json --out-dir D:/x/out
"""
import argparse
import hashlib
import json
import math
import os
import shutil
import sys

from PIL import Image, ImageDraw


# ----------------------------------------------------------------------------- IO
def sha256_bytes(b):
    return hashlib.sha256(b).hexdigest().upper()


def load_sheet(path):
    raw = open(path, "rb").read()
    if len(raw) != 768 * 768 * 4:
        raise ValueError("%s: expected raw 768x768 RGBA, got %d bytes" % (path, len(raw)))
    return Image.frombytes("RGBA", (768, 768), raw), sha256_bytes(raw)


def get_cell(sheet, d, W, H):
    return sheet.crop(((d % 4) * W, (d // 4) * H, (d % 4) * W + W, (d // 4) * H + H))


def bounds(cell, thr=8):
    return cell.getchannel("A").point(lambda v: 255 if v > thr else 0).getbbox()


# ------------------------------------------------------------------------- metrics
def foot_center(cell, bb, band_pct=0.14, min_band=8, alpha=64):
    """Ground anchor = midpoint of both boot extents in the bottom band.
    Returns continuous pixel-centre x coordinate (pixel i spans [i, i+1])."""
    px = cell.load()
    band = max(min_band, int((bb[3] - bb[1]) * band_pct))
    xs = [x for y in range(max(bb[1], bb[3] - band), bb[3])
          for x in range(bb[0], bb[2]) if px[x, y][3] > alpha]
    if not xs:
        return 0.5 * (bb[0] + bb[2]), None, None
    return 0.5 * (min(xs) + max(xs) + 1), min(xs), max(xs)


def head_region(cell, bb, top_frac=0.32):
    """x-extent of the hat/face silhouette (top part) and neck row."""
    px = cell.load()
    h = bb[3] - bb[1]
    y1 = bb[1] + int(h * top_frac)
    xs = [x for y in range(bb[1], y1) for x in range(bb[0], bb[2]) if px[x, y][3] > 32]
    hx0, hx1 = (min(xs), max(xs)) if xs else (bb[0], bb[2])
    neck_y = bb[1] + int(h * 0.52)
    return hx0, hx1, y1, neck_y


# ---------------------------------------------------------------------- body pose
def _premul_sample(px, sx, sy, W, H):
    """Bilinear premultiplied RGBA sample; out of bounds = transparent."""
    if sx < 0 or sy < 0 or sx > W - 1 or sy > H - 1:
        return (0.0, 0.0, 0.0, 0.0)
    x0 = int(sx); y0 = int(sy)
    fx = sx - x0; fy = sy - y0
    x1 = min(x0 + 1, W - 1); y1 = min(y0 + 1, H - 1)
    acc = [0.0, 0.0, 0.0, 0.0]
    for (xx, yy, w) in ((x0, y0, (1 - fx) * (1 - fy)), (x1, y0, fx * (1 - fy)),
                        (x0, y1, (1 - fx) * fy), (x1, y1, fx * fy)):
        if w <= 0.0:
            continue
        r, g, b, a = px[xx, yy]
        if a == 0:
            continue
        k = w * (a / 255.0)
        acc[0] += r * k; acc[1] += g * k; acc[2] += b * k; acc[3] += k
    if acc[3] <= 1e-6:
        return (0.0, 0.0, 0.0, 0.0)
    return (acc[0] / acc[3], acc[1] / acc[3], acc[2] / acc[3], acc[3] * 255.0)


def pose_map(x, y, top_y, pivot_y, top_shift, sy):
    """Forward map of one source pixel centre (x, y) -> (x', y').
    Above the ankle: vertical scale sy about pivot_y + horizontal shear that is
    0 at the ankle and top_shift at the top of the idle bbox. Boots untouched."""
    if y >= pivot_y:
        return x, float(y)
    y2 = pivot_y - (pivot_y - y) * sy
    t = (pivot_y - y) / float(pivot_y - top_y)
    return x + top_shift * t, y2


def transform_body(cell, top_y, pivot_y, top_shift, sy):
    """Inverse-map the idle cell with a smooth (bilinear, premultiplied) warp."""
    W, H = cell.size
    src = cell.load()
    out = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    dst = out.load()
    ys_max = min(H - 1, int(math.ceil(pivot_y + (pivot_y - top_y) * sy)) + 2)
    for y in range(H):
        if y >= pivot_y:
            # boots: byte-identical copy (fast path)
            for x in range(W):
                dst[x, y] = src[x, y]
            continue
        for x in range(W):
            y2 = pivot_y - (pivot_y - y) / sy
            if y2 < -1 or y2 > H:
                continue
            t = (pivot_y - y2) / float(pivot_y - top_y)
            x2 = x - top_shift * t
            r, g, b, a = _premul_sample(src, x2, y2, W, H)
            ai = int(a + 0.5)
            if ai <= 0:
                continue
            dst[x, y] = (int(max(0, min(255, r + 0.5))),
                         int(max(0, min(255, g + 0.5))),
                         int(max(0, min(255, b + 0.5))),
                         ai)
    return out


# -------------------------------------------------------------------- candy cane
def cane_points(A, B, theta, curl, R, hook_drop):
    pts = [(0.0, B), (0.0, -A)]
    n = 22
    for i in range(1, n + 1):
        ang = math.pi + math.pi * i / n
        pts.append((R + R * math.cos(ang), -A + R * math.sin(ang)))
    pts.append((2 * R, -A + hook_drop * R))
    if curl < 0:
        pts = [(-x, y) for (x, y) in pts]
    th = math.radians(theta)
    ct, st = math.cos(th), math.sin(th)
    return [(x * ct - y * st, x * st + y * ct) for (x, y) in pts], ct, st


def render_cane(grip, A, B, theta, curl, palette, width=13.5, R=20.0, drop=0.86, S=4):
    """Draw the candy cane around `grip` (floats, cell pixel-centre coords).
    Returns (cell 192x384 image, cane_bbox, info)."""
    W, H = 192, 384
    rp, ct, st = cane_points(A, B, theta, curl, R, drop)
    pad = width + 6.0
    minx = min(p[0] for p in rp) - pad; maxx = max(p[0] for p in rp) + pad
    miny = min(p[1] for p in rp) - pad; maxy = max(p[1] for p in rp) + pad
    w = int(math.ceil(maxx - minx)); h = int(math.ceil(maxy - miny))
    ox = -minx; oy = -miny
    cv = Image.new("RGBA", (w * S, h * S), (0, 0, 0, 0))
    dr = ImageDraw.Draw(cv)
    white = tuple(palette["white"]) + (255,)
    red = tuple(palette["red"]) + (255,)
    line = tuple(palette["line"]) + (255,)

    def P(x, y):
        return ((ox + x) * S, (oy + y) * S)

    for col, ww in ((line, width + 5.0), (white, width)):
        for i in range(len(rp) - 1):
            x0, y0 = rp[i]; x1, y1 = rp[i + 1]
            dr.line([P(x0, y0), P(x1, y1)], fill=col, width=int(round(ww * S)))
        for i in range(len(rp)):
            x0, y0 = rp[i]
            rr = ww / 2.0
            dr.ellipse([P(x0 - rr, y0 - rr), P(x0 + rr, y0 + rr)], fill=col)
    # red stripes (same recipe as task-96: 33px period, 52% duty, screen-aligned)
    yy = Image.new("RGBA", cv.size, (0, 0, 0, 0))
    yd = ImageDraw.Draw(yy)
    period, duty = 33.0, 0.52
    for i in range(len(rp) - 1):
        x0, y0 = rp[i]; x1, y1 = rp[i + 1]
        seg = math.hypot(x1 - x0, y1 - y0)
        n = max(1, int(seg / 1.6))
        for k in range(n + 1):
            t = k / n
            x = x0 + (x1 - x0) * t; y = y0 + (y1 - y0) * t
            lx = x * ct + y * st; ly = -x * st + y * ct
            if ((ly + lx * 0.85) % period) < period * duty:
                rr = 4.4
                yd.ellipse([P(x - rr, y - rr), P(x + rr, y + rr)], fill=red)
    for i in range(len(rp) - 1):
        x0, y0 = rp[i]; x1, y1 = rp[i + 1]
        yd.line([P(x0 + width * 0.30, y0), P(x1 + width * 0.30, y1)],
                fill=(150, 28, 24, 150), width=max(1, int(width * 0.14 * S)))
    mask = cv.getchannel("A")
    yy.putalpha(Image.composite(yy.getchannel("A"), Image.new("L", cv.size, 0), mask))
    cv.alpha_composite(yy)

    small = cv.resize((w, h), Image.LANCZOS)
    cell = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    px = int(round(grip[0] + minx)); py = int(round(grip[1] + miny))
    cell.alpha_composite(small, (px, py))
    bb = cell.getchannel("A").getbbox()
    hook_center = (grip[0] + rp[-1][0] - (0 if curl > 0 else 0), grip[1] + rp[-1][1])
    return cell, bb, {"cane_bbox": list(bb) if bb else None, "theta": round(theta, 2),
                      "A": round(A, 1), "B": round(B, 1), "R": R, "w": w, "h": h}


def fit_cane(grip, A, B, theta, curl, palette, shape, max_bottom, margin=3,
             width=13.5, R=20.0, drop=0.86, min_fit=0.45):
    """Render the cane about the FIXED grip, shrinking only if the cell would
    clip it. The grip never moves (that was the task-96 'detached cane' bug)."""
    W, H = shape
    f = 1.0
    last = None
    while f >= min_fit - 1e-9:
        cw = width * max(0.80, f)
        cell, bb, info = render_cane(grip, A * f, B * f, theta, curl, palette,
                                     width=cw, R=max(12.0, R * f), drop=drop)
        last = (cell, bb, info, f)
        if not bb:
            break
        ok = (bb[0] >= margin and bb[2] <= W - margin and
              bb[1] >= margin and bb[3] <= max_bottom)
        if ok:
            break
        f = round(f - 0.02, 2)
    cell, bb, info, f = last
    info["fit"] = round(f, 3)
    return cell, bb, info


# ------------------------------------------------------------------------- build
def build_state(cfg, sheets, state):
    W, H = cfg["cell"]
    pal = cfg["cane"]
    idle = sheets["idle"]
    out = Image.new("RGBA", (768, 768), (0, 0, 0, 0))
    pose = cfg["poses"][state]
    facing = cfg["facing"]
    hands = cfg["hand"]
    meta_dirs = []
    for d in range(8):
        body = get_cell(idle, d, W, H)
        bb = bounds(body, cfg.get("alpha_bounds", 8))
        bh = bb[3] - bb[1]; bw = bb[2] - bb[0]
        top, bottom = bb[1], bb[3]
        pivot = bottom - int(round(bh * cfg.get("ankle_pct", 0.12)))
        hx0, hx1, hy1, neck_y = head_region(body, bb, cfg.get("head_top_frac", 0.32))

        # ---- stance / body pose (boots untouched; foot anchor invariant)
        if pose.get("lean_mode") == "sweep":
            sgn = 1.0 if pose["cane"]["dx"][d] >= 0 else -1.0
            top_shift = sgn * pose.get("shear", 13.0)
        else:
            top_shift = facing[d] * pose.get("shear_facing", 0.0) + pose.get("shear_base", 0.0)
        sy = pose.get("sy", 1.0)
        bodyT = transform_body(body, top, pivot, top_shift, sy)

        # ---- grip = weapon glove centre, transformed with the body
        gsx, gsy = hands[d]
        gx, gy = pose_map(float(gsx), float(gsy), top, pivot, top_shift, sy)

        # ---- cane geometry
        c = pose["cane"]
        R = float(pal.get("hook_r", 20.0))
        if c["mode"] == "hat_plus":
            above = c["above_hat"]
            A = (gy - (top - above)) - R
            body_cx = 0.5 * (bb[0] + bb[2])
            target_x = gx + (body_cx - gx) * c.get("tilt_to_center", 0.5)
            s = max(-0.62, min(0.62, (target_x - gx) / max(1.0, A + R)))
            theta = math.degrees(math.asin(s))
            B = c.get("B", 40)
            dx = None; dy = None
        elif c["mode"] == "low_sweep":
            dx = c["dx"][d]
            dy = (bottom - c.get("gap_bottom", 8) - R - 7) - gy
            dy = max(c.get("min_dy", 44), dy)
            L = math.hypot(dx, dy)
            A = L - R
            theta = math.degrees(math.atan2(dx, -dy))
            B = c.get("B", 28)
        else:
            raise ValueError("unknown cane mode %r" % c["mode"])
        if dx is not None:
            curl = 1 if dx >= 0 else -1          # hook leads the sweep
        else:
            curl = 1 if gx < 0.5 * (bb[0] + bb[2]) else -1  # hook curls over the head
        max_bottom = bottom if c["mode"] == "low_sweep" else bottom
        cane, cbb, cinfo = fit_cane((gx, gy), A, B, theta, curl, pal, (W, H), max_bottom,
                                    width=pal.get("width", 13.5), R=R,
                                    drop=pal.get("hook_drop", 0.86))
        # ---- composite: body -> cane -> (head restore for raised) -> glove on top
        cell = bodyT.copy()
        cell.alpha_composite(cane)
        layer = pose.get("layer", "behind")
        if layer == "behind":
            # cane goes behind the HAT/FACE only (head oval + margin) so it never
            # covers the face while staying visible in front of the torso.
            m = cfg.get("head_margin", 4)
            bp = bodyT.load(); cp = cell.load()
            for y in range(0, min(neck_y, H)):
                for x in range(max(0, hx0 - m), min(W, hx1 + m)):
                    p = bp[x, y]
                    if p[3] > 0:
                        cp[x, y] = p
        # --- glove on top of the shaft (always) -> hand visibly grips the cane
        rx, ry = cfg.get("hand_rx", 15.0), cfg.get("hand_ry", 17.0)
        bp = bodyT.load(); cp = cell.load()
        y0 = max(0, int(gy - ry)); y1 = min(H - 1, int(gy + ry))
        x0 = max(0, int(gx - rx)); x1 = min(W - 1, int(gx + rx))
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                u = (x + 0.5 - gx) / rx; v = (y + 0.5 - gy) / ry
                if u * u + v * v <= 1.0:
                    p = bp[x, y]
                    if p[3] > 0:
                        cp[x, y] = p
        out.paste(cell, ((d % 4) * W, (d // 4) * H))

        nbb = bounds(cell, cfg.get("alpha_bounds", 8))
        foot_cx, minx, maxx = foot_center(cell, nbb, cfg.get("foot_band_pct", 0.14),
                                          cfg.get("foot_min_band", 8), cfg.get("foot_alpha", 64))
        # anchor is the IDLE foot center; for combat cells the boots are untouched
        # so the idle foot x is still the foot centre of the transformed cell.
        idle_foot_cx = cfg["_idle_metrics"][d]["foot_cx"]
        anchor = (idle_foot_cx - nbb[0]) / float(nbb[2] - nbb[0])
        anchor = max(0.05, min(0.95, anchor))
        info = {
            "dir": d, "state": state, "layer": layer, "lean_x": round(top_shift, 2), "sy": sy,
            "grip": [round(gx, 2), round(gy, 2)], "glove_src": [gsx, gsy],
            "cane": cinfo, "curl": curl,
            "body_bbox": list(nbb), "idle_bbox": list(bb),
            "foot_cx": round(foot_cx, 2), "idle_foot_cx": round(idle_foot_cx, 2),
            "anchor_frac": round(anchor, 6),
        }
        meta_dirs.append(info)
    return out, meta_dirs


def run(cfg_path, out_dir=None, source_dir=None):
    cfg = json.load(open(cfg_path, encoding="utf-8"))
    if source_dir:
        cfg["source_dir"] = source_dir
    if out_dir:
        cfg["out_dir"] = out_dir
    src = cfg["source_dir"]; out_dir = cfg["out_dir"]
    W, H = cfg["cell"]; prefix = cfg.get("prefix", "")
    os.makedirs(out_dir, exist_ok=True)
    idle, idle_sha = load_sheet(os.path.join(src, prefix + "idle.rgba"))
    # idle metrics (single source of truth for anchor + head/ankle geometry)
    metrics = []
    for d in range(8):
        c = get_cell(idle, d, W, H)
        bb = bounds(c, cfg.get("alpha_bounds", 8))
        fc, xmin, xmax = foot_center(c, bb, cfg.get("foot_band_pct", 0.14),
                                     cfg.get("foot_min_band", 8), cfg.get("foot_alpha", 64))
        metrics.append({"dir": d, "bbox": list(bb), "foot_cx": fc, "foot_x": [xmin, xmax],
                        "body_cx": 0.5 * (bb[0] + bb[2])})
    cfg["_idle_metrics"] = metrics
    sheets = {"idle": idle}
    meta = {"config": {k: v for k, v in cfg.items() if not k.startswith("_")},
            "idle": metrics, "states": {}}
    for s in cfg["copy_states"]:
        raw = open(os.path.join(src, prefix + s + ".rgba"), "rb").read()
        open(os.path.join(out_dir, prefix + s + ".rgba"), "wb").write(raw)
        meta["states"][s] = {"copied": True, "sha256": sha256_bytes(raw)}
        print("copy  %-8s %s" % (s, meta["states"][s]["sha256"][:16]))
    for s in cfg["generate_states"]:
        sheet, dirs = build_state(cfg, sheets, s)
        raw = sheet.tobytes()
        assert len(raw) == 768 * 768 * 4
        p = os.path.join(out_dir, prefix + s + ".rgba")
        open(p, "wb").write(raw)
        meta["states"][s] = {"sha256": sha256_bytes(raw), "dirs": dirs}
        print("build %-8s %s fit=%s" % (s, meta["states"][s]["sha256"][:16],
                                        [x["cane"]["fit"] for x in dirs]))
    meta["source_idle_sha256"] = idle_sha
    json.dump(meta, open(os.path.join(out_dir, "meta.json"), "w", encoding="utf-8"), indent=1)
    print("meta ->", os.path.join(out_dir, "meta.json"))
    return meta


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--config", required=True)
    ap.add_argument("--out-dir")
    ap.add_argument("--source-dir")
    a = ap.parse_args()
    run(a.config, a.out_dir, a.source_dir)
