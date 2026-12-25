"""Detect brown glove blobs in hand region of idle/walk/walkB cells."""
import os, sys, json
from collections import deque
from PIL import Image, ImageDraw

SRC = r"D:\DragonRajaClient\data"
OUT = r"D:\BuildTools\santa-style-unify-assets\evidence"
W, H = 192, 384

def load(name):
    raw = open(os.path.join(SRC, f"gm_santa_v2_{name}.rgba"), "rb").read()
    return Image.frombytes("RGBA", (768, 768), raw)

def brown(px):
    r, g, b, a = px
    if a < 128: return False
    return 65 <= r <= 165 and 28 <= g <= 100 and 12 <= b <= 72 and r - g >= 28 and g - b >= 8 and r > g * 1.32

res = {}
for name in ["idle", "walk", "walkB"]:
    im = load(name)
    res[name] = {}
    for d in range(8):
        c = im.crop(((d % 4) * W, (d // 4) * H, (d % 4) * W + W, (d // 4) * H + H))
        px = c.load()
        seen = [[False] * W for _ in range(H)]
        comps = []
        for y in range(170, 300):
            for x in range(W):
                if seen[y][x] or not brown(px[x, y]): continue
                q = deque([(x, y)]); seen[y][x] = True; pts = []
                while q:
                    cx, cy = q.popleft(); pts.append((cx, cy))
                    for dx, dy in ((1,0),(-1,0),(0,1),(0,-1)):
                        nx, ny = cx + dx, cy + dy
                        if 0 <= nx < W and 170 <= ny < 300 and not seen[ny][nx] and brown(px[nx, ny]):
                            seen[ny][nx] = True; q.append((nx, ny))
                if len(pts) >= 80:
                    xs = [p[0] for p in pts]; ys = [p[1] for p in pts]
                    comps.append({"n": len(pts), "cx": round(sum(xs)/len(xs),1), "cy": round(sum(ys)/len(ys),1),
                                  "bbox": [min(xs), min(ys), max(xs)+1, max(ys)+1]})
        comps.sort(key=lambda c: c["cx"])
        res[name][str(d)] = comps
        print(name, "d%d" % d, [(c["cx"], c["cy"], c["n"], c["bbox"]) for c in comps])
json.dump(res, open(os.path.join(OUT, "gloves.json"), "w"), indent=1)

# debug overlay: mark comps on all8 sheets
for name in ["idle", "walk", "walkB"]:
    im = load(name)
    out = Image.new("RGB", (768, 768), (84, 104, 124))
    for d in range(8):
        c = im.crop(((d % 4) * W, (d // 4) * H, (d % 4) * W + W, (d // 4) * H + H))
        bg = Image.new("RGBA", (W, H), (84, 104, 124, 255)); bg.alpha_composite(c)
        out.paste(bg.convert("RGB"), ((d % 4) * W, (d // 4) * H))
    dr = ImageDraw.Draw(out)
    for d in range(8):
        ox, oy = (d % 4) * W, (d // 4) * H
        for i, c in enumerate(res[name][str(d)]):
            bb = c["bbox"]
            dr.rectangle([ox + bb[0], oy + bb[1], ox + bb[2], oy + bb[3]], outline=(0, 255, 0), width=2)
            dr.text((ox + bb[0], oy + bb[1] - 11), "%d:%d,%d" % (i, c["cx"], c["cy"]), fill=(0, 255, 255))
    out.save(os.path.join(OUT, "gloves_%s.png" % name))
