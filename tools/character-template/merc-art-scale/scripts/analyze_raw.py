import numpy as np, json, os
from PIL import Image
RAW = r'D:\BuildTools\merc-art-2001-assets\out'
OUT = r'D:\BuildTools\merc-art-scale-assets\evidence'
CLS = ['warrior', 'mage', 'priest', 'rogue']
STATES = ['idle', 'walk', 'battle', 'attack1', 'attack2', 'bar', 'bardrink']

def load(cls, st):
    return np.frombuffer(open(os.path.join(RAW, f'gm_merc_{cls}_{st}.rgba'), 'rb').read(), dtype=np.uint8).reshape(768, 768, 4)

def cell(a, d):
    return a[(d // 4) * 384:(d // 4 + 1) * 384, (d % 4) * 192:(d % 4 + 1) * 192]

def stats(c, th=40):
    al = c[:, :, 3]
    ys, xs = np.where(al > th)
    if len(xs) == 0: return None
    # solid (non-hairline) mask: pixels with >=3 alpha neighbours in 3x3
    m = al > th
    p = np.pad(m.astype(np.uint8), 1)
    nb = p[:-2, :-2] + p[:-2, 1:-1] + p[:-2, 2:] + p[1:-1, :-2] + p[1:-1, 1:-1] + p[1:-1, 2:] + p[2:, :-2] + p[2:, 1:-1] + p[2:, 2:]
    solid = m & (nb >= 5)
    ys2, xs2 = np.where(solid)
    sb = [int(xs2.min()), int(ys2.min()), int(xs2.max()) + 1, int(ys2.max()) + 1] if len(xs2) else None
    return dict(bbox=[int(xs.min()), int(ys.min()), int(xs.max()) + 1, int(ys.max()) + 1],
                solid=sb,
                h=int(ys.max() - ys.min() + 1), w=int(xs.max() - xs.min() + 1),
                solidH=(sb[3] - sb[1]) if sb else 0,
                cx=round(float(xs.mean()), 1), cy=round(float(ys.mean()), 1),
                bottom=int(ys.max()) + 1, n=int(m.sum()))

out = {}
for cls in CLS:
    out[cls] = {}
    for st in STATES:
        a = load(cls, st)
        out[cls][st] = [stats(cell(a, d)) for d in range(8)]

print('=== d0 (front) cell stats: bbox, height (incl. weapon), solid body height ===')
for cls in CLS:
    for st in STATES:
        s = out[cls][st][0]
        print(f'{cls:8s} {st:9s} bbox={s["bbox"]} h={s["h"]:3d} w={s["w"]:3d} solid={s["solid"]} solidH={s["solidH"]:3d} cx={s["cx"]} bottom={s["bottom"]}')

print('\n=== bar vs bardrink per class x dir: bbox(top,bottom,cx) + solid top/bottom ===')
for cls in CLS:
    for d in range(8):
        b = out[cls]['bar'][d]; k = out[cls]['bardrink'][d]
        print(f'{cls:8s} d{d} bar bbox={b["bbox"]} solid={b["solid"]} | drink bbox={k["bbox"]} solid={k["solid"]} | dTop={k["bbox"][1]-b["bbox"][1]:+d} dBottom={k["bbox"][3]-b["bbox"][3]:+d} dCx={k["cx"]-b["cx"]:+.1f}')

print('\n=== solid body top/bottom + head ratio (d0) ===')
for cls in CLS:
    b = out[cls]['bar'][0]; k = out[cls]['bardrink'][0]
    i = out[cls]['idle'][0]
    print(f'{cls:8s} idle solidH={i["solidH"]} (bbox {i["h"]}) | bar solidH={b["solidH"]} | drink solidH={k["solidH"]}')

json.dump(out, open(os.path.join(OUT, 'raw_cell_stats.json'), 'w'), indent=1)
print('\nsaved raw_cell_stats.json')
