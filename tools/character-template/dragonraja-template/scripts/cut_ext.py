"""Cut the EXTENDED one-shot repaints (run / hurt / die) into raw sheets.

Seeds: seeds/<cls>_ext_run_hurt.png (8 dirs x 4 rows: run46, run48, hurt51, hurt50)
       seeds/<cls>_ext_die.png      (8 dirs x 4 rows: die53, die51, die50, die52 lying)
Template: cell 128x256, 8 cols, 4 rows, s_ext=2.0 (see build_ext_templates.py).
Raw scale: class_scale * (main_template_s / 2.0), where main_template_s = 2.0833 male / 2.1127 female
  -> the extended bodies keep the SAME raw body scale as the main 6-state sheets (native px -> raw px).
Anchor: run/hurt = lower-body mass centroid x=96, bottom=362; die = bbox centre x=96, bottom=362
  (upright falling frames centred; lying frame centred & shrunk to fit the 192-wide cell if needed).
Outputs: out/gm_merc_<cls>_{run,run2,hurt,hurt2,die1,die2,die3,die4}.rgba + ext_meta.json
"""
import sys, pathlib, json, hashlib
import numpy as np
sys.path.insert(0, str(pathlib.Path(__file__).parent))
import cut_once as C

ROOT = C.ROOT; SEED = C.SEED; OUT = C.OUT; EV = C.EV
MAIN_S = {"warrior": 2.0833333, "mage": 2.0833333, "priest": 2.1126761, "rogue": 2.1126761}
EXT_S = 2.0
SEX = {"warrior": "male", "mage": "male", "priest": "female", "rogue": "female"}
# allow_clip: run/hurt/falling frames are action poses -> weapon/limb tips may touch the raw cell side
# (<=36 columns, recorded); the lying death frame (die4) must never be cut -> shrunken to fit instead.
PLAN = {"run_hurt": [("run", "mass", 36), ("run2", "mass", 36), ("hurt", "mass", 36), ("hurt2", "mass", 36)],
        "die": [("die1", "bbox", 36), ("die2", "bbox", 36), ("die3", "bbox", 36), ("die4", "bbox", 0)]}
CELL_W, CELL_H = 128, 256


def main():
    meta = json.loads((ROOT / "compose_meta.json").read_text(encoding="utf-8"))
    out = {"constants": {"ext_s": EXT_S, "cell": [CELL_W, CELL_H], "anchor": [C.ANCHOR_X, C.ANCHOR_Y]}, "classes": {}}
    for cls in C.CLASSES:
        class_scale = meta["classes"][cls]["scale"]
        raw_scale = class_scale * (MAIN_S[cls] / EXT_S)
        cm = {"raw_scale": round(raw_scale, 5), "class_scale": class_scale, "states": {}}
        for kind, plan in PLAN.items():
            seed = SEED / f"{cls}_ext_{kind}.png"
            img = C.Image.open(seed)
            keyed = C.key_green(img)
            assert keyed.shape[:2] == (1024, 1024), keyed.shape
            for r, (state, amode, aclip) in enumerate(plan):
                sheet = np.zeros((768, 768, 4), dtype=np.uint8)
                sm = {"anchor_mode": amode, "allow_clip_cols": aclip, "raw_scale": round(raw_scale, 5), "dirs": []}
                for d in range(8):
                    cell = keyed[r * CELL_H:(r + 1) * CELL_H, d * CELL_W:(d + 1) * CELL_W].copy()
                    cell[..., :3] = C.despill(cell[..., :3])
                    placed, info = C.place_cell(cell, raw_scale, allow_clip=aclip, anchor_mode=amode, max_width=0)
                    sheet[(d // 4) * 384:(d // 4) * 384 + 384, (d % 4) * 192:(d % 4) * 192 + 192] = placed
                    fa = C.foot_anchor(placed); ma = C.mass_anchor(placed)
                    al = placed[..., 3] > 24
                    bboxCx = (fa["bbox"][0] + fa["bbox"][2]) / 2.0
                    ax_ = bboxCx if amode == "bbox" else ma[0]
                    sm["dirs"].append({"d": d, "place_scale": round(info["scale"], 4), "shrunk": info["shrunk"],
                                       "bboxH": fa["bboxH"], "bbox": fa["bbox"], "anchorErr": round(ax_ - C.ANCHOR_X, 2),
                                       "bottom": fa["bottom"],
                                       "edgeL": int(al[:, 0].sum()), "edgeR": int(al[:, -1].sum()),
                                       "edgeT": int(al[0].sum()), "edgeB": int(al[-1].sum()),
                                       "clipCols": [info["clipL"], info["clipR"]]})
                sheet = C.enhance(sheet)
                (OUT / f"gm_merc_{cls}_{state}.rgba").write_bytes(sheet.tobytes())
                cm["states"][state] = sm
                print(f"[{cls}] {state}: raw_scale={raw_scale:.4f} bboxH={[d['bboxH'] for d in sm['dirs']]} shrunk={sum(1 for d in sm['dirs'] if d['shrunk'])}", flush=True)
        out["classes"][cls] = cm
    (ROOT / "ext_meta.json").write_text(json.dumps(out, indent=1), encoding="utf-8")
    print("DONE")


if __name__ == "__main__":
    main()
