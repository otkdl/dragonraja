"""MERC-ART-SCALE: sharpen the 28 MERC-ART-2001 raw sheets for the 1280x720 client.

Why: at 1280x720 the 768x768 raw sheets are box-downsampled ~3.2x to a ~66px
world sprite.  The 2001 art was tuned for a 250px cell and looks soft when it
shrinks.  This pass keeps geometry/alpha/anchors bit-identical and only:
  * unsharp-masks RGB (radius 1.8 raw px ~ 0.55 display px, amount 90%)
  * adds a mild local-contrast / saturation lift so armour plates, faces and
    hair read at 76px instead of smearing into the floor.
Alpha is NOT touched (anchors/footCx/bottom stay exactly as verified by
verify_sheets_2001.py), and green-fringe stats are recorded.

Usage: python enhance_sheets.py [--out DIR] [--radius 1.8] [--percent 90] [--sat 1.06] [--dry]
"""
import argparse, hashlib, json, os, pathlib, shutil
import numpy as np
from PIL import Image, ImageFilter

ROOT = pathlib.Path(r'D:\BuildTools\merc-art-scale-assets')
SRC = pathlib.Path(r'D:\BuildTools\merc-art-2001-assets\out')
CLS = ['warrior', 'mage', 'priest', 'rogue']
STATES = ['idle', 'walk', 'battle', 'attack1', 'attack2', 'bar', 'bardrink']

ap = argparse.ArgumentParser()
ap.add_argument('--out', default=str(ROOT / 'out'))
ap.add_argument('--radius', type=float, default=1.8)
ap.add_argument('--percent', type=int, default=90)
ap.add_argument('--threshold', type=int, default=3)
ap.add_argument('--sat', type=float, default=1.06)
ap.add_argument('--dry', action='store_true')
a = ap.parse_args()
OUT = pathlib.Path(a.out)
OUT.mkdir(parents=True, exist_ok=True)

def fringe(rgba):
    """green-dominant pixels near an alpha edge (what a bad key would leave)."""
    r, g, b, al = [rgba[..., i].astype(np.int16) for i in range(4)]
    edge = (al > 8) & (al < 248)
    chroma = g - np.maximum(r, b)
    return dict(edge_px=int(edge.sum()), green_edge_px=int((edge & (chroma > 22)).sum()),
                opaque_green_px=int(((al >= 248) & (chroma > 40)).sum()))

stats = {'params': {'radius': a.radius, 'percent': a.percent, 'threshold': a.threshold, 'sat': a.sat}, 'files': {}}
for cls in CLS:
    for st in STATES:
        name = f'gm_merc_{cls}_{st}.rgba'
        raw = (SRC / name).read_bytes()
        arr = np.frombuffer(raw, dtype=np.uint8).reshape(768, 768, 4).copy()
        alpha = arr[..., 3].copy()
        # --- post-compose green-fringe despill ------------------------------
        # task-132 keyed the green screen BEFORE the LANCZOS cell resize; PIL
        # resizes RGBA without premultiplying, so RGB of alpha=0 green
        # background pixels bled back into the semi-transparent silhouette edge
        # (measured 54,488 edge px with chroma>22 across the 28 sheets, up to
        # 255).  Second despill pass on the finished sheet: only pixels with
        # green dominance are touched (interior already has chroma<=12), so
        # costume greens stay intact.
        f = arr[..., :3].astype(np.float32)
        ch0 = f[..., 1] - np.maximum(f[..., 0], f[..., 2])
        f[..., 1] = np.where(ch0 > 18, np.maximum(f[..., 0], f[..., 2]) + np.minimum(ch0, 10), f[..., 1])
        f = np.clip(f + 0.5, 0, 255).astype(np.uint8)
        rgb = Image.fromarray(f, 'RGB')
        sharp = rgb.filter(ImageFilter.UnsharpMask(radius=a.radius, percent=a.percent, threshold=a.threshold))
        s = np.asarray(sharp).astype(np.float32)
        # mild saturation lift around luma (only where opaque enough; RGB of
        # transparent pixels does not matter, alpha is untouched)
        luma = s @ np.array([0.299, 0.587, 0.114], dtype=np.float32)
        s = luma[..., None] + (s - luma[..., None]) * a.sat
        s = np.clip(s + 0.5, 0, 255).astype(np.uint8)
        # final despill after unsharp/saturation (sharpening the G channel can
        # re-create a small green excess on the silhouette edge)
        fs = s.astype(np.float32)
        ch1 = fs[..., 1] - np.maximum(fs[..., 0], fs[..., 2])
        fs[..., 1] = np.where(ch1 > 20, np.maximum(fs[..., 0], fs[..., 2]) + 8, fs[..., 1])
        s = np.clip(fs + 0.5, 0, 255).astype(np.uint8)
        out = np.dstack([s, alpha])
        fo = fringe(out)
        assert fo['green_edge_px'] == 0, (name, fo)
        if not a.dry:
            (OUT / name).write_bytes(out.tobytes())
        stats['files'][name] = dict(src_sha256=hashlib.sha256(raw).hexdigest(),
                                    out_sha256=hashlib.sha256(out.tobytes()).hexdigest(),
                                    alpha_identical=bool(np.array_equal(alpha, np.frombuffer(raw, np.uint8).reshape(768, 768, 4)[..., 3])),
                                    **fo)
        print(f'{name:34s} alpha_same={stats["files"][name]["alpha_identical"]} edge_green={fo["green_edge_px"]}')

h = hashlib.sha256()
for cls in CLS:
    for st in STATES:
        h.update((OUT / f'gm_merc_{cls}_{st}.rgba').read_bytes() if not a.dry else b'')
stats['bundle_sha256'] = h.hexdigest()
(OUT.parent / 'evidence' / 'enhance_stats.json').write_text(json.dumps(stats, indent=1))
print('bundle', stats['bundle_sha256'])
