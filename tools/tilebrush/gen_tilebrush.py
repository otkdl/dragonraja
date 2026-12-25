# -*- coding: utf-8 -*-
"""MAP-UX-1: generate the full-TILE brush library catalog + thumbnails.

Input : a .map file (read-only) and gm-client/data/gm-thumbs/tile/<back>.bmp
Output: <out>/gm-tilebrush.tsv  and  <out>/brush/<id>.bmp  (64x64, 24-bit BMP)
        <out>/tilebrush-summary.json

The library lists every distinct runtime TILE combination of the map
(back+front+empty1+rooftype+roof+show_roof+frontoffset), grouped into
  0 地面 Ground    back only
  1 前景 Front     back + front
  2 屋顶 Roof      back + roof
  3 复合 Composite back + front + roof
sorted by category then usage count (descending).

Thumbnails: the back layer is the real decoded ground thumbnail
(data/gm-thumbs/tile/<back>.bmp).  front/roof layer images are NOT available
offline in gm-client (only back was decoded for the ground picker), so those
layers are drawn as labelled badges (amber F<id>, purple R<id>) plus a
category colour bar.  The brush itself always carries the exact full TILE
bits, so painting is pixel-exact; only the catalog preview is schematic.

Usage:
  <bundled python> gen_tilebrush.py --map D:/DragonRajaGM/gm-client/map/SCHOLIUM2.map \
      --tile-thumbs D:/DragonRajaGM/gm-client/data/gm-thumbs/tile \
      --out D:/BuildTools/map-editor-ux-assets/out/gm-thumbs
"""
import argparse, collections, json, os, struct, sys

CAT_NAME = ["ground", "front", "roof", "combo"]
CAT_ZH = ["地面", "前景", "屋顶", "复合"]
CAT_EN = ["Ground", "Front", "Roof", "Composite"]
CAT_COLOR = [(96, 200, 120), (255, 170, 60), (190, 120, 255), (80, 220, 230)]


def read_map(path):
    b = open(path, "rb").read()
    w, h = struct.unpack_from("<HH", b, 2)
    n = w * h
    if len(b) < 6 + n * 8:
        raise SystemExit("truncated map: %s" % path)
    tiles = struct.unpack_from("<%dQ" % n, b, 6)
    return w, h, tiles


def decode(v):
    back = v & 0xFFF
    front = (v >> 12) & 0xFFF
    empty1 = (v >> 24) & 1
    rooftype = (v >> 25) & 1
    roof = (v >> 32) & 0xFFF
    show = (v >> 44) & 1
    fo = (v >> 45) & 0x3FF
    return back, front, empty1, rooftype, roof, show, fo


def cat_of(front, roof):
    if front == 0 and roof == 0:
        return 0
    if roof == 0:
        return 1
    if front == 0:
        return 2
    return 3


def make_thumb(back, front, roof, cat, tile_thumbs):
    from PIL import Image, ImageDraw
    img = Image.new("RGB", (64, 64), (26, 32, 40))
    try:
        bp = os.path.join(tile_thumbs, "%d.bmp" % back)
        if os.path.exists(bp):
            src = Image.open(bp).convert("RGB")
            img = src.resize((64, 64), Image.NEAREST)
        else:
            d = ImageDraw.Draw(img)
            d.text((6, 24), "B%d" % back, fill=(200, 210, 220))
    except Exception:
        pass
    d = ImageDraw.Draw(img, "RGBA")
    # real front image only if it happens to be a decoded back thumbnail
    if front:
        fp = os.path.join(tile_thumbs, "%d.bmp" % front)
        if os.path.exists(fp):
            try:
                fi = Image.open(fp).convert("RGBA").resize((64, 64), Image.NEAREST)
                img.paste(fi, (0, 0), fi)
                d = ImageDraw.Draw(img, "RGBA")
            except Exception:
                pass
    # category colour bar (top 5px)
    d.rectangle([0, 0, 63, 4], fill=CAT_COLOR[cat] + (255,))
    # layer badges: F<front> amber, R<roof> purple
    x = 2
    if front:
        label = "F%d" % front
        tw = 6 * len(label) + 4
        d.rectangle([x, 52, min(62, x + tw), 63], fill=(120, 62, 10, 235))
        d.text((x + 2, 53), label, fill=(255, 230, 170, 255))
        x += tw + 2
    if roof:
        label = "R%d" % roof
        tw = 6 * len(label) + 4
        d.rectangle([x, 52, min(62, x + tw), 63], fill=(70, 30, 110, 235))
        d.text((x + 2, 53), label, fill=(235, 210, 255, 255))
    return img


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--map", default=r"D:/DragonRajaGM/gm-client/map/SCHOLIUM2.map")
    ap.add_argument("--tile-thumbs", default=r"D:/DragonRajaGM/gm-client/data/gm-thumbs/tile")
    ap.add_argument("--out", default=r"D:/BuildTools/map-editor-ux-assets/out/gm-thumbs")
    ap.add_argument("--no-thumbs", action="store_true")
    ap.add_argument("--preview", default="", help="optional contact-sheet PNG path")
    args = ap.parse_args()

    w, h, tiles = read_map(args.map)
    map_name = os.path.splitext(os.path.basename(args.map))[0].upper()
    combos = collections.OrderedDict()
    for idx, v in enumerate(tiles):
        d = decode(v)
        # runtime forces show_roof=0 (ResetRuntimeFromBase); catalog mirrors it
        key = (d[0], d[1], d[2], d[3], d[4], 0, d[6])
        if key not in combos:
            combos[key] = {"uses": 0, "sx": idx % w, "sy": idx // w}
        combos[key]["uses"] += 1

    rows = []
    for key, meta in combos.items():
        back, front, empty1, rooftype, roof, show, fo = key
        cat = cat_of(front, roof)
        rows.append({"key": key, "cat": cat, "uses": meta["uses"], "sx": meta["sx"], "sy": meta["sy"]})
    rows.sort(key=lambda r: (r["cat"], -r["uses"], r["key"]))

    os.makedirs(args.out, exist_ok=True)
    brush_dir = os.path.join(args.out, "brush")
    os.makedirs(brush_dir, exist_ok=True)

    tsv_path = os.path.join(args.out, "gm-tilebrush.tsv")
    counts = collections.Counter()
    preview_imgs = []
    with open(tsv_path, "w", encoding="utf-8", newline="\n") as f:
        f.write("# MAP-UX-1 full-TILE brush library. fields: id cat back front roof empty1 rooftype show fo uses sx sy map\n")
        for i, r in enumerate(rows, 1):
            back, front, empty1, rooftype, roof, show, fo = r["key"]
            f.write("%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%s\n" % (
                i, r["cat"], back, front, roof, empty1, rooftype, show, fo,
                r["uses"], r["sx"], r["sy"], map_name))
            counts[CAT_NAME[r["cat"]]] += 1
            if not args.no_thumbs:
                img = make_thumb(back, front, roof, r["cat"], args.tile_thumbs)
                img.save(os.path.join(brush_dir, "%d.bmp" % i))
                if args.preview and len(preview_imgs) < 240 and (i <= 24 or i % 37 == 0):
                    preview_imgs.append((i, img))
        f.flush()

    summary = {
        "map": map_name, "width": w, "height": h, "tiles": w * h,
        "distinct_combos": len(rows), "categories": dict(counts),
        "tsv": tsv_path, "brush_dir": brush_dir,
        "thumbnails": 0 if args.no_thumbs else len(rows),
        "note": "back preview = real gm-thumbs/tile BMP; front/roof shown as F/R badges (layer art not decoded offline)",
    }
    with open(os.path.join(args.out, "tilebrush-summary.json"), "w", encoding="utf-8") as f:
        json.dump(summary, f, ensure_ascii=False, indent=2)

    if args.preview and preview_imgs:
        from PIL import Image, ImageDraw
        cols = 12
        cell = 72
        rows_n = (len(preview_imgs) + cols - 1) // cols
        sheet = Image.new("RGB", (cols * cell, rows_n * cell), (16, 20, 26))
        dd = ImageDraw.Draw(sheet)
        for k, (i, img) in enumerate(preview_imgs):
            x = (k % cols) * cell
            y = (k // cols) * cell
            sheet.paste(img, (x + 4, y + 4))
            dd.text((x + 6, y + 58), "#%d" % i, fill=(220, 220, 210))
        sheet.save(args.preview)
    print(json.dumps(summary, ensure_ascii=False))
    print("rows:", len(rows), "categories:", dict(counts))


if __name__ == "__main__":
    main()
