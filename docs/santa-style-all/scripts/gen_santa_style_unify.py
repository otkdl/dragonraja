"""SANTA-STYLE-ALL: unify all 8 directions x all 6 states to the idle/walk/walkB
cartoon design.

Audit (evidence/before_all8x6.png):
  idle/walk/walkB   all 8 dirs = round big-head cartoon Santa, consistent;
  battle/attack1/2  dir0 = same idle design (task-92 patch), dirs 1..7 = old
                    slim semi-realistic design -> two styles switch on turn.

Fix: combat sheets are rebuilt from the SAME per-direction idle body (pixel
identical art), with a candy-cane prop (drawn procedurally in the assets'
palette) composited at the genuine idle glove position:
  battle  = cane held planted on the ground beside the boot;
  attack1 = cane raised high above the hat, lower end lifted off the ground;
  attack2 = cane swung down across the front, hook low near the ground.
The idle pixel art of each direction is untouched -> face/hat/beard/body/
palette/scale are identical to idle/walk/walkB in every direction.  Only the
cane extends the cell alpha bbox; GmDevVisual_DrawSanta compensates with
drawH=65*bboxH/idleBboxH and anchorFrac=(idle bbox centre - bbox left)/bboxW,
so the body stays exactly 65px tall and at the idle x for all states/dirs.

idle/walk/walkB are byte-identical to the source.  Source is READ-ONLY.
"""
import os, sys, math, json, shutil, hashlib
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = r"D:\DragonRajaClient\data"
BASE_SRC = r"D:\DragonRajaGM\docs\refs"   # == baseline hashes (pre task-92)
OUT = os.path.join(HERE, "out")
BASE = os.path.join(HERE, "baseline")
WT = r"D:\Dragonraja-worktrees\fix-santa-style\服务端\Client\Debug"
W, H = 192, 384

# idle glove centres (cell coords), from brown-glove blob detection + grid check
GRIP_PRIMARY = {0: (22, 240), 1: (150, 250), 2: (106, 255), 3: (36, 252),
                4: (19, 244), 5: (155, 253), 6: (84, 256), 7: (41, 251)}
# other visible glove per direction (used to pick the best swinging hand)
GRIP_ALT = {0: (169, 240), 1: (26, 231), 2: None, 3: None,
            4: (171, 245), 5: None, 6: None, 7: (164, 232)}

# candy-cane palette sampled from the existing candy-cane art
WHITE = (245, 236, 219, 255)
RED = (201, 45, 38, 255)
LINE = (82, 31, 25, 255)
CW, CR, CH = 13.5, 20.0, 0.86  # cane width, hook radius, hook drop


def load(dirp, name):
    raw = open(os.path.join(dirp, f"gm_santa_v2_{name}.rgba"), "rb").read()
    assert len(raw) == 768 * 768 * 4
    return Image.frombytes("RGBA", (768, 768), raw), hashlib.sha256(raw).hexdigest().upper()


def get_cell(im, d):
    return im.crop(((d % 4) * W, (d // 4) * H, (d % 4) * W + W, (d // 4) * H + H))


def cane_layer(A, B, theta, curl, grip, width=CW, R=CR, hook_drop=CH, scale=4.0):
    """Candy cane, rotated theta deg clockwise about the local origin and
    translated so the origin sits at `grip`; returned on a 192x384 cell."""
    pts = [(0.0, B), (0.0, -A)]
    N = 22
    for i in range(1, N + 1):
        ang = math.pi + math.pi * i / N  # 180 -> 360 through 270 (top)
        pts.append((R + R * math.cos(ang), -A + R * math.sin(ang)))
    pts.append((2 * R, -A + hook_drop * R))
    if curl < 0:
        pts = [(-x, y) for (x, y) in pts]
    th = math.radians(theta)
    ct, st = math.cos(th), math.sin(th)
    rp = [(x * ct - y * st, x * st + y * ct) for (x, y) in pts]

    S = int(round(scale))
    LW = 560
    cv = Image.new("RGBA", (LW * S, LW * S), (0, 0, 0, 0))
    dr = ImageDraw.Draw(cv)
    O = LW * S / 2.0
    def P(x, y):
        return (O + x * S, O + y * S)
    for col, ww in ((LINE, width + 5.0), (WHITE, width)):
        for i in range(len(rp) - 1):
            x0, y0 = rp[i]; x1, y1 = rp[i + 1]
            dr.line([P(x0, y0), P(x1, y1)], fill=col, width=int(round(ww * S)))
            dr.ellipse([O + (x0 - ww / 2) * S, O + (y0 - ww / 2) * S, O + (x0 + ww / 2) * S, O + (y0 + ww / 2) * S], fill=col)
        x0, y0 = rp[-1]
        dr.ellipse([O + (x0 - width / 2 - 2.5) * S, O + (y0 - width / 2 - 2.5) * S, O + (x0 + width / 2 + 2.5) * S, O + (y0 + width / 2 + 2.5) * S], fill=LINE)
        dr.ellipse([O + (x0 - width / 2) * S, O + (y0 - width / 2) * S, O + (x0 + width / 2) * S, O + (y0 + width / 2) * S], fill=WHITE)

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
                yd.ellipse([P(x - rr, y - rr), P(x + rr, y + rr)], fill=RED)
    for i in range(len(rp) - 1):
        x0, y0 = rp[i]; x1, y1 = rp[i + 1]
        yd.line([P(x0 + width * 0.30, y0), P(x1 + width * 0.30, y1)], fill=(150, 28, 24, 150), width=max(1, int(width * 0.14 * S)))
    mask = cv.getchannel("A")
    yy.putalpha(Image.composite(yy.getchannel("A"), Image.new("L", cv.size, 0), mask))
    cv.alpha_composite(yy)

    small = cv.resize((LW, LW), Image.LANCZOS)
    cell = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    cell.alpha_composite(small, (int(round(grip[0] - LW / 2.0)), int(round(grip[1] - LW / 2.0))))
    return cell


def best_cane(A, B, theta, curl, grip, idle_bottom, max_x=190):
    """Render, shrinking about the grip only if the cane would leave the cell;
    then translate so it stays inside the cell and its lowest pixel does not go
    below the idle boots' bottom (keeps the boots on the ground shadow)."""
    f = 1.0
    layer = None
    for _ in range(6):
        layer = cane_layer(A * f, B * f, theta, curl, grip, width=CW * max(0.78, f), R=CR * max(0.78, f))
        bb = layer.getchannel("A").getbbox()
        if bb is None:
            return layer, f, (0, 0)
        bw, bh = bb[2] - bb[0], bb[3] - bb[1]
        if bb[2] <= max_x and bb[0] >= 2 and bb[1] >= 2:
            break
        over = max(bb[2] - max_x, 2 - bb[0], 0) / float(max(1, bw))
        if over <= 0.0:
            break
        f *= max(0.55, 0.94 - over)
    bb = layer.getchannel("A").getbbox()
    dx = 0
    if bb[2] > max_x: dx = max_x - bb[2]
    elif bb[0] < 2: dx = 2 - bb[0]
    dy = 0
    if bb[1] < 2: dy = 2 - bb[1]
    if dx or dy:
        shifted = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        shifted.alpha_composite(layer, (int(dx), int(dy)))
        layer = shifted
    bb = layer.getchannel("A").getbbox()
    if bb[3] > idle_bottom:
        dy2 = idle_bottom - bb[3]
        shifted = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        shifted.alpha_composite(layer, (0, int(dy2)))
        layer = shifted
        dy += dy2
    return layer, f, (int(dx), int(dy))


def build():
    os.makedirs(OUT, exist_ok=True)
    os.makedirs(BASE, exist_ok=True)
    idle_sheet, _ = load(SRC, "idle")
    meta = {}
    for name in ("battle", "attack1", "attack2"):
        base, base_sha = load(SRC, name)
        if not os.path.exists(os.path.join(BASE, f"gm_santa_v2_{name}.rgba")):
            shutil.copyfile(os.path.join(BASE_SRC, f"gm_santa_v2_{name}.rgba"), os.path.join(BASE, f"gm_santa_v2_{name}.rgba"))
        sheet = Image.new("RGBA", (768, 768), (0, 0, 0, 0))
        per_dir = []
        for d in range(8):
            body = get_cell(idle_sheet, d)
            ibb = body.getchannel("A").getbbox()
            idle_bottom = ibb[3]
            candidates = [GRIP_PRIMARY[d]] + ([GRIP_ALT[d]] if GRIP_ALT[d] else [])
            if name == "battle":
                A, B, theta = 150, 78, 0
                trials = [(GRIP_PRIMARY[d], 0)]
            elif name == "attack1":
                A, B = 200, 8
                trials = [(GRIP_PRIMARY[d], (1 if GRIP_PRIMARY[d][0] < 96 else -1) * 7.0)]
            else:
                A, B = 150, 20
                trials = [(g, (1 if g[0] < 96 else -1) * 100.0) for g in candidates]
            best = None
            for g, th in trials:
                curl_s = 1 if g[0] < 96 else -1
                layer, f, (dx, dy) = best_cane(A, B, th, curl_s, g, idle_bottom)
                bb = layer.getchannel("A").getbbox()
                cost = (abs(dx) + abs(dy)) + (1.0 - f) * 120.0
                if best is None or cost < best[0]:
                    best = (cost, g, th, curl_s, layer, f, dx, dy, bb)
            cost, g, th, curl_s, layer, f, dx, dy, bb = best
            cell = body.copy()
            cell.alpha_composite(layer)
            cbb = cell.getchannel("A").getbbox()
            per_dir.append({"dir": d, "grip": [g[0], g[1]], "grip_after": [g[0] + dx, g[1] + dy],
                            "theta": round(th, 1), "fit": round(f, 3), "shift": [dx, dy],
                            "idle_bbox": list(ibb), "cell_bbox": list(cbb), "cane_bbox": list(bb),
                            "body_pixel_identical": None})
            sheet.paste(cell, ((d % 4) * W, (d // 4) * H))
        raw = sheet.tobytes()
        assert len(raw) == 768 * 768 * 4
        p = os.path.join(OUT, f"gm_santa_v2_{name}.rgba")
        open(p, "wb").write(raw)
        if os.path.isdir(WT):
            shutil.copyfile(p, os.path.join(WT, f"gm_santa_v2_{name}.rgba"))
        meta[name] = {"sha256": hashlib.sha256(raw).hexdigest().upper(), "dirs": per_dir}
        print(name, meta[name]["sha256"][:16], "fit:", [x["fit"] for x in per_dir], "shift:", [x["shift"] for x in per_dir])
    json.dump(meta, open(os.path.join(HERE, "evidence", "after_meta.json"), "w"), indent=1)
    for name in ("idle", "walk", "walkB"):
        shutil.copyfile(os.path.join(SRC, f"gm_santa_v2_{name}.rgba"), os.path.join(OUT, f"gm_santa_v2_{name}.rgba"))
        if os.path.isdir(WT):
            shutil.copyfile(os.path.join(SRC, f"gm_santa_v2_{name}.rgba"), os.path.join(WT, f"gm_santa_v2_{name}.rgba"))


if __name__ == "__main__":
    build()
