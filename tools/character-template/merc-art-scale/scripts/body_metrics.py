import struct, numpy as np, os
from PIL import Image
E = r'D:\BuildTools\merc-art-scale-assets\evidence'
D = r'D:\BuildTools\batch-hover-client\Char'

def parse(fn):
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

def decode(w, h, data, unit=2):
    a = np.zeros((h, w), dtype=bool); p = 0; rows = 0
    while p + 2 <= len(data) and rows < h:
        x = 0
        while p + 2 <= len(data) and struct.unpack_from('<H', data, p)[0] != 0xFFFF:
            skip, leng = struct.unpack_from('<HH', data, p); p += 4
            x += skip // unit; n = leng // 2
            for k in range(n):
                if 0 <= x + k < w: a[rows, x + k] = True
            x += n; p += leng
        if p + 2 <= len(data) and struct.unpack_from('<H', data, p)[0] == 0xFFFF: p += 2
        rows += 1
    return a

def prof(mask):
    ys = np.where(mask.any(axis=1))[0]
    top, bot = int(ys.min()), int(ys.max()) + 1
    ws = mask.sum(axis=1)
    return top, bot, ws

for name, fn in [('male', '001000.spr'), ('female', '000000.spr')]:
    s = parse(fn)
    for k in [(0, 1), (0, 0)]:
        xl, yl, ox, oy, data = s[k]; a = decode(xl, yl, data)
        top, bot, ws = prof(a)
        # head = first rows until width jumps to shoulder (>= 1.8x min head width)
        print(name, k, 'xl,yl', xl, yl, 'rows top,bot', top, bot, 'widths', [int(ws[t]) if t < len(ws) else 0 for t in range(0, min(yl, 24))])

RAW = r'D:\BuildTools\merc-art-2001-assets\out'
for cls in ['warrior', 'mage', 'priest', 'rogue']:
    for st in ['idle', 'bar']:
        a = np.frombuffer(open(os.path.join(RAW, f'gm_merc_{cls}_{st}.rgba'), 'rb').read(), dtype=np.uint8).reshape(768, 768, 4)
        c = a[0:384, 0:192]; m = c[:, :, 3] > 64
        top, bot, ws = prof(m)
        print(cls, st, 'top,bot', top, bot, 'h', bot - top, 'row widths every 8 rows from top:', [int(ws[t]) for t in range(top, bot, 8)])
