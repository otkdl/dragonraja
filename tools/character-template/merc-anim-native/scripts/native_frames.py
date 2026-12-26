"""Decode default player 001000.spr (male) / 000000.spr (female) native frames.
Outputs refs/native_<sex>_d<d>_j<j>.png (RGBA native 1:1) + metadata JSON.
Read-only source: D:\\BuildTools\\batch-hover-client\\Char (copy of client Char).
"""
import struct, json, pathlib, sys
import numpy as np
from PIL import Image

SRC = pathlib.Path(r"D:\BuildTools\batch-hover-client\Char")
ROOT = pathlib.Path(r"D:\BuildTools\merc-anim-native-assets")
REF = ROOT / "refs"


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


def decode(w, h, data, unit=2):
    rgb = np.zeros((h, w, 3), dtype=np.uint8); a = np.zeros((h, w), dtype=bool)
    p = 0; rows = 0
    while p + 2 <= len(data) and rows < h:
        x = 0
        while p + 2 <= len(data) and struct.unpack_from("<H", data, p)[0] != 0xFFFF:
            skip, leng = struct.unpack_from("<HH", data, p); p += 4
            x += skip // unit; n = leng // 2
            for k in range(n):
                if p + 2 * k + 2 <= len(data) and 0 <= x + k < w:
                    v = struct.unpack_from("<H", data, p + 2 * k)[0]
                    r = (v >> 11) & 31; g = (v >> 5) & 63; b = v & 31
                    rgb[rows, x + k] = (r * 255 // 31, g * 255 // 63, b * 255 // 31)
                    a[rows, x + k] = True
            x += n; p += leng
        if p + 2 <= len(data) and struct.unpack_from("<H", data, p)[0] == 0xFFFF:
            p += 2
        rows += 1
    return rgb, a


def main():
    REF.mkdir(parents=True, exist_ok=True)
    meta = {}
    for fn, name in [("001000.spr", "male"), ("000000.spr", "female")]:
        sp, n = parse(fn)
        m = {"frames": n, "src": str(SRC / fn), "dirs": {}}
        for d in range(8):
            dm = {}
            for j in range(n):
                v = sp.get((d, j))
                if not v:
                    continue
                xl, yl, ox, oy, data = v
                rgb, a = decode(xl, yl, data)
                ys, xs = np.where(a)
                if not len(xs):
                    continue
                bb = [int(xs.min()), int(ys.min()), int(xs.max()) + 1, int(ys.max()) + 1]
                im = Image.fromarray(np.dstack([rgb, (a * 255).astype(np.uint8)]))
                im.save(REF / f"native_{name}_d{d}_j{j}.png")
                # lower-body centroid (bottom 25% rows)
                low = a[max(0, bb[3] - max(4, (bb[3] - bb[1]) // 4)):bb[3]]
                ly, lx = np.where(low)
                dm[str(j)] = {"xl": xl, "yl": yl, "ox": ox, "oy": oy, "bbox": bb,
                              "w": bb[2] - bb[0], "h": bb[3] - bb[1],
                              "foot_cx": round(float(bb[0] + lx.mean()) if len(lx) else 0, 2)}
            m["dirs"][str(d)] = dm
        meta[name] = m
        print(name, "frames/dir", n)
    (ROOT / "refs" / "native_frames_meta.json").write_text(json.dumps(meta, indent=1), encoding="utf-8")
    # dump d0 anchors / bbox for key frames
    for name in ("male", "female"):
        dm = meta[name]["dirs"]["0"]
        print("==", name, "d0")
        for j in (1, 2, 3, 4, 5, 6, 7, 8, 9, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 56):
            if str(j) in dm:
                v = dm[str(j)]
                print(j, "bbox", v["bbox"], "ox,oy", v["ox"], v["oy"], "h", v["h"], "foot_cx", v["foot_cx"])


if __name__ == "__main__":
    main()
