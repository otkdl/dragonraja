"""Build EXTENDED default-body templates for the missing states (run / hurt / die).

Rows (from native 001000/000000.spr + 001/000AniTable.bin):
  ext A (run+hurt): run frame46, run frame48, hurt frame51, hurt frame50
  ext B (die):      die frame53, die frame51, die frame50, die frame52 (lying on ground)
Layout: 8 columns = d0..d7; 4 rows; cell 128x256; 1024x1024 total; s_ext=2.0;
ground baseline y=230 inside the cell, centred x=64; pure green #00FF00, no text/grid.
Same adult body/sprites as the main template; a class repaint uses this + the same 2001 refs.
"""
import pathlib, json, hashlib, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
sys.path.insert(0, str(pathlib.Path(__file__).parent))
import build_gender_templates as B

TPL = pathlib.Path(r"D:\BuildTools\merc-art-template-assets\templates")
EXT = {"run_hurt": [("run", 46), ("run", 48), ("hurt", 51), ("hurt", 50)],
       "die": [("die", 53), ("die", 51), ("die", 50), ("die", 52)]}
CELL_W, CELL_H = 128, 256
S_EXT = 2.0
BASE_Y = 230


def build(sex, fn):
    sp, n = B.parse(fn)
    out = {}
    for name, rows in EXT.items():
        maxw = 0; maxh = 0
        for st, j in rows:
            for d in range(8):
                rgb, a, _ = B.frame_rgba(sp, d, j)
                maxw = max(maxw, a.shape[1]); maxh = max(maxh, a.shape[0])
        W = 8 * CELL_W; H = len(rows) * CELL_H
        sheet = np.zeros((H, W, 3), dtype=np.uint8); sheet[:] = (0, 255, 0)
        for r, (st, j) in enumerate(rows):
            for d in range(8):
                rgb, a, geo = B.frame_rgba(sp, d, j)
                h, w = a.shape
                tw, th = max(1, int(round(w * S_EXT))), max(1, int(round(h * S_EXT)))
                im = Image.fromarray(np.dstack([rgb, (a * 255).astype(np.uint8)]), "RGBA").resize((tw, th), Image.LANCZOS)
                arr = np.asarray(im).astype(np.float32); al = arr[..., 3:4] / 255.0
                dst = arr[..., :3] * al + np.array([0, 255, 0], dtype=np.float32) * (1 - al)
                px = d * CELL_W + CELL_W // 2 - tw // 2; py = r * CELL_H + BASE_Y - th
                assert px >= d * CELL_W and px + tw <= (d + 1) * CELL_W and py >= r * CELL_H, (name, st, d, px, py, tw, th)
                sheet[py:py + th, px:px + tw] = np.clip(dst + 0.5, 0, 255).astype(np.uint8)
        p = TPL / f"base_{sex}_ext_{name}_8x4.png"
        Image.fromarray(sheet, "RGB").save(p)
        meta = {"sex": sex, "kind": name, "rows": rows, "cell": [CELL_W, CELL_H], "size": [W, H], "s_ext": S_EXT,
                "baseline_y_in_cell": BASE_Y, "center_x_in_cell": CELL_W // 2, "native_max_wh": [maxw, maxh],
                "sha256": hashlib.sha256(p.read_bytes()).hexdigest()}
        (TPL / f"base_{sex}_ext_{name}.json").write_text(json.dumps(meta, indent=1), encoding="utf-8")
        out[name] = meta
        print(sex, name, "rows", rows, "maxwh", maxw, maxh, "sha", meta["sha256"][:12])
    return out


if __name__ == "__main__":
    for sex, fn in [("male", "001000.spr"), ("female", "000000.spr")]:
        build(sex, fn)
