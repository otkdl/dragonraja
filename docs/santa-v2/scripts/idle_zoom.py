from PIL import Image, ImageDraw
im = Image.frombytes("RGBA", (768, 768), open(r"D:\DragonRajaClient\data\gm_santa_v2_idle.rgba", "rb").read())
bg = Image.new("RGBA", (1536, 1536), (70, 80, 95, 255))
big = im.resize((1536, 1536), Image.LANCZOS)
bg.alpha_composite(big)
d = ImageDraw.Draw(bg)
for di in range(8):
    ox = (di % 4) * 384
    oy = (di // 4) * 768
    for gx in range(0, 192, 24):
        x = ox + gx * 2
        d.line([(x, oy), (x, oy + 768)], fill=(0, 255, 255), width=1)
        if gx and di in (0, 1, 2, 3):
            d.text((x + 2, oy + 2), str(gx), fill=(255, 255, 0, 255))
    for gy in range(0, 384, 24):
        y = oy + gy * 2
        d.line([(ox, y), (ox + 384, y)], fill=(0, 255, 255), width=1)
        if gy and di % 4 == 0:
            d.text((ox + 2, y + 2), str(gy), fill=(255, 255, 0, 255))
    d.text((ox + 4, oy + 740), "dir%d" % di, fill=(255, 255, 0, 255))
bg.convert("RGB").save(r"D:\BuildTools\santa-v2-assets\evidence\idle_zoom_grid.png")
print("ok")
