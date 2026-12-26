"""Evidence for the EXTENDED states (run / hurt / die), all OFFLINE composites (NOT live screenshots)."""
import json, pathlib, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
sys.path.insert(0, str(pathlib.Path(__file__).parent))
import render_evidence as R

OUT = R.OUT; EV = R.EV; CLASSES = R.CLASSES; CN = R.CN
EXT_ROWS = ["run", "run2", "hurt", "hurt2", "die1", "die2", "die3", "die4"]
CN_ROW = {"run": "run A (native run46)", "run2": "run B (native run48)", "hurt": "hurt 1 (native attacked51)",
          "hurt2": "hurt 2 (native attacked50)", "die1": "die 1 (native die53)", "die2": "die 2 (native die51)",
          "die3": "die 3 (native die50)", "die4": "die 4 lying (native die52)"}


def contact(cls):
    raws = {s: R.load_raw(OUT / f"gm_merc_{cls}_{s}.rgba") for s in EXT_ROWS}
    base = R.load_raw(OUT / f"gm_merc_{cls}_idle.rgba")
    colW, rowH = 160, 196; left = 150; top = 30
    W = left + 8 * colW; H = top + len(EXT_ROWS) * rowH
    c = R.new_canvas(W, H)
    for ri, st in enumerate(EXT_ROWS):
        for di in range(8):
            ax = left + di * colW + colW // 2; ay = top + ri * rowH + 150
            R.draw_merc(c, raws[st], st, di, ax, ay, zoom=2.0, shadow="native", shadow_raw=(base if st in ("hurt", "hurt2", "die1", "die2", "die3", "die4") else None), bar=False)
    im = Image.fromarray(c); dr = ImageDraw.Draw(im); f = R.font(13); fb = R.font(13)
    for ri, st in enumerate(EXT_ROWS):
        dr.text((4, top + ri * rowH + 62), CN_ROW[st], fill=(255, 236, 160), font=fb)
    for di in range(8):
        dr.text((left + di * colW + colW // 2 - 18, 8), f"d{di}", fill=(255, 236, 160), font=f)
    dr.text((left, H - 20), f"{CN[cls]} {cls} | EXT states from ONE ext-template repaint each (native run46/48, hurt51/50, die53/51/50/52) @ game 2x, same class scale, native shadow", fill=(225, 230, 205), font=f)
    im.save(EV / f"ext_{cls}_frames_2x.png")


def gif(cls):
    z = 1.35; gw, gh = 8 * 108, 156
    base = R.load_raw(OUT / f"gm_merc_{cls}_idle.rgba")
    def frame(states, label):
        gc = R.new_canvas(gw, gh)
        for di in range(8):
            R.draw_merc(gc, R.load_raw(OUT / f"gm_merc_{cls}_{states[di % len(states)]}.rgba"), states[0], di, 54 + di * 108, 126, zoom=z,
                        shadow="native", shadow_raw=(R.load_raw(OUT / f"gm_merc_{cls}_{states[0]}.rgba")))
        gim = Image.fromarray(gc); ImageDraw.Draw(gim).text((4, 2), label, fill=(255, 240, 180), font=R.font(11))
        return gim
    # run: A/B alternating
    frames = [frame(["run"], f"{cls} run A (ACTION_RUN cf 0-5)"), frame(["run2"], f"{cls} run B (ACTION_RUN cf 6-11)")]
    frames[0].save(EV / f"run_{cls}_8dir_anim.gif", save_all=True, append_images=frames[1:], duration=220, loop=0, optimize=False)
    # hurt: 51 -> 50
    frames = [frame(["hurt"], f"{cls} hurt 1 (ACTION_ATTACKED)"), frame(["hurt2"], f"{cls} hurt 2")]
    frames[0].save(EV / f"hurt_{cls}_8dir_anim.gif", save_all=True, append_images=frames[1:], duration=150, loop=0, optimize=False)
    # die: 53 -> 51 -> 50 -> 52, hold last
    frames = [frame([s], f"{cls} {s} (ACTION_DIE)") for s in ["die1", "die2", "die3", "die4"]]
    frames[0].save(EV / f"die_{cls}_8dir_anim.gif", save_all=True, append_images=frames[1:], duration=[150, 150, 150, 700], loop=0, optimize=False)


if __name__ == "__main__":
    for cls in CLASSES:
        contact(cls); gif(cls); print("ext evidence", cls, flush=True)
