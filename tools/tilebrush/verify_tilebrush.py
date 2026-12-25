# -*- coding: utf-8 -*-
"""MAP-UX-1 static self-check of the generated full-TILE brush library.

Verifies, against the read-only source .map:
  * TSV covers every distinct runtime TILE combination exactly once,
  * category / uses / representative source cell are correct,
  * each row's (back,front,empty1,rooftype,roof,show=0,fo) reproduces the map
    tile bits at (sx,sy) (attr bits excluded, show_roof forced 0 as runtime),
  * every thumbnail exists and is a 64x64 24-bit BMP,
  * category filter counts (all/ground/front/roof/combo) are consistent.

Usage: <bundled python> verify_tilebrush.py
"""
import collections, os, struct, sys

MAP = r"D:/DragonRajaGM/gm-client/map/SCHOLIUM2.map"
OUT = r"D:/BuildTools/map-editor-ux-assets/out/gm-thumbs"
TSV = os.path.join(OUT, "gm-tilebrush.tsv")
BRUSH = os.path.join(OUT, "brush")


def bits_of(back, front, empty1, rooftype, roof, show, fo):
    return (back & 0xFFF) | ((front & 0xFFF) << 12) | ((empty1 & 1) << 24) | ((rooftype & 1) << 25) | \
           ((roof & 0xFFF) << 32) | ((show & 1) << 44) | ((fo & 0x3FF) << 45)


def decode_map(v):
    return (v & 0xFFF, (v >> 12) & 0xFFF, (v >> 24) & 1, (v >> 25) & 1, (v >> 32) & 0xFFF, 0, (v >> 45) & 0x3FF)


def cat_of(front, roof):
    if front == 0 and roof == 0:
        return 0
    if roof == 0:
        return 1
    if front == 0:
        return 2
    return 3


def main():
    b = open(MAP, "rb").read()
    w, h = struct.unpack_from("<HH", b, 2)
    tiles = struct.unpack_from("<%dQ" % (w * h), b, 6)
    combos = collections.OrderedDict()
    for idx, v in enumerate(tiles):
        key = decode_map(v)
        if key not in combos:
            combos[key] = {"uses": 0, "sx": idx % w, "sy": idx // w}
        combos[key]["uses"] += 1

    rows = []
    for ln in open(TSV, encoding="utf-8"):
        if ln.startswith("#") or not ln.strip():
            continue
        t = ln.rstrip("\n").split("\t")
        assert len(t) == 13, "bad column count: %r" % (t,)
        rows.append(t)

    errs = []
    if len(rows) != len(combos):
        errs.append("row count %d != distinct combos %d" % (len(rows), len(combos)))
    seen = set()
    cat_tsv = collections.Counter()
    for i, t in enumerate(rows, 1):
        bid, cat, back, front, roof, empty1, rooftype, show, fo, uses, sx, sy, mp = \
            int(t[0]), int(t[1]), int(t[2]), int(t[3]), int(t[4]), int(t[5]), int(t[6]), int(t[7]), int(t[8]), int(t[9]), int(t[10]), int(t[11]), t[12]
        if bid != i:
            errs.append("row %d id=%d" % (i, bid))
        key = (back, front, empty1, rooftype, roof, show, fo)
        if key in seen:
            errs.append("duplicate combo at %d: %r" % (i, key))
        seen.add(key)
        if key not in combos:
            errs.append("row %d not in map: %r" % (i, key))
            continue
        meta = combos[key]
        if uses != meta["uses"]:
            errs.append("row %d uses %d != %d" % (i, uses, meta["uses"]))
        if (sx, sy) != (meta["sx"], meta["sy"]):
            errs.append("row %d src (%d,%d) != (%d,%d)" % (i, sx, sy, meta["sx"], meta["sy"]))
        if cat != cat_of(front, roof):
            errs.append("row %d cat %d != %d" % (i, cat, cat_of(front, roof)))
        if show != 0:
            errs.append("row %d show=%d (runtime must be 0)" % (i, show))
        if mp != "SCHOLIUM2":
            errs.append("row %d map=%s" % (i, mp))
        # reproduce the raw map tile bits at the representative source cell (attrs masked, show=0)
        raw = tiles[sy * w + sx]
        raw_key = decode_map(raw)
        if raw_key != key:
            errs.append("row %d src cell raw combo %r != key %r" % (i, raw_key, key))
        visual_mask = ((1 << 12) - 1) | (((1 << 12) - 1) << 12) | (1 << 24) | (1 << 25) | (((1 << 12) - 1) << 32) | (1 << 44) | (0x3FF << 45)
        if (raw & visual_mask) != bits_of(back, front, empty1, rooftype, roof, 0, fo):
            errs.append("row %d bit layout mismatch at src (%d,%d)" % (i, sx, sy))
        cat_tsv[cat] += 1
        bp = os.path.join(BRUSH, "%d.bmp" % i)
        if not os.path.exists(bp):
            errs.append("row %d missing thumb %s" % (i, bp))
        else:
            hd = open(bp, "rb").read(54)
            if hd[:2] != b"BM":
                errs.append("row %d thumb not BMP" % i)
            else:
                bw, bh, planes, bpp = struct.unpack_from("<iiHH", hd, 18)
                if (bw, bh, bpp) != (64, 64, 24):
                    errs.append("row %d thumb %dx%d/%d" % (i, bw, bh, bpp))
        if len(errs) > 20:
            break

    # category filter counts the client will show
    all_rows = [r for r in rows]
    for c, name in enumerate(["all", "ground", "front", "roof", "combo"]):
        got = len(all_rows) if c == 0 else sum(1 for r in rows if int(r[1]) == c - 1)
        print("filter %-6s -> %d" % (name, got))
    print("rows=%d distinct_combos=%d tiles=%d cats=%s" % (len(rows), len(combos), w * h, dict(cat_tsv)))
    print("thumbs=%d bytes=%d" % (len(os.listdir(BRUSH)), sum(os.path.getsize(os.path.join(BRUSH, f)) for f in os.listdir(BRUSH))))
    if errs:
        print("FAILED:")
        for e in errs[:20]:
            print("  -", e)
        sys.exit(1)
    print("OK: TSV <-> map <-> thumbnails consistent")


if __name__ == "__main__":
    main()
