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
# ALL ext cells use bbox-centre anchor x=96 (wide run/hurt poses are centred, so the whole
# silhouette fits the 192-wide cell with no side clipping); per-cell height is normalised to the
# template-expected body height; allow_clip=0 -> the few cells wider than 188 raw are shrunk just
# enough to fit (recorded as hRatio / shrunk; no weapon/cape is cut off).
# body height = 100% of template-expected (no per-direction shrinking!); the very few cells whose
# weapon/cape physically extends widths beyond the 192-raw cell are centred and allowed to clip at
# most 32 raw columns (~9.7 px display) at the side; everything else is 0 clip.
# Anchors: run/hurt/die1/die2 = lower-body mass centroid x=96 (feet/body axis pinned, same as idle/walk,
# no horizontal foot jump when switching idle->run/hurt/falling); die3/die4 = bbox centre (lying/collapsing).
# Body height is normalised per direction to the template-expected height; wide weapon/cape tips may clip
# up to 52 raw columns (~15.8 px display) on a few widest run/hurt/die1-3 frames (most cells far less); die4 is NEVER clipped (shrunk to fit).
PLAN = {"run_hurt": [("run", "mass", 56), ("run2", "mass", 48), ("hurt", "mass", 52), ("hurt2", "mass", 48)],
        "die": [("die1", "mass", 48), ("die2", "mass", 48), ("die3", "bbox", 40), ("die4", "bbox", 0)]}
CELL_W, CELL_H = 128, 256


def template_ink_heights(path, cell_w, cell_h, rows):
    """ink bbox height (alpha>24) per (row, dir) of a green template, measured with the same keying as seeds."""
    img = C.Image.open(path); k = C.key_green(img)
    out = {}
    for r in range(rows):
        for d in range(8):
            cell = k[r * cell_h:(r + 1) * cell_h, d * cell_w:(d + 1) * cell_w]
            fa = C.foot_anchor(cell)
            out[(r, d)] = fa["bboxH"] if fa else 0
    return out


def main():
    meta = json.loads((ROOT / "compose_meta.json").read_text(encoding="utf-8"))
    out = {"constants": {"ext_s": EXT_S, "cell": [CELL_W, CELL_H], "anchor": [C.ANCHOR_X, C.ANCHOR_Y]}, "classes": {}}
    for cls in C.CLASSES:
        class_scale = meta["classes"][cls]["scale"]
        sex = SEX[cls]
        # per-direction body-height normalisation (reviewer finding): target raw bbox height for each
        # ext cell = main idle raw height[d] * (ext native-body height / idle native-body height),
        # where the native-body ratio is measured on the two green templates at their own scales.
        tpl_idle = template_ink_heights(ROOT / "templates" / f"base_{sex}_repaint_8x6.png", 128, 170, 6)
        idle_raw = C.Image.open if False else None
        raw_idle = np.frombuffer((OUT / f"gm_merc_{cls}_idle.rgba").read_bytes(), dtype=np.uint8).reshape(768, 768, 4)
        idle_raw_h = []
        for d in range(8):
            cell = raw_idle[(d // 4) * 384:(d // 4) * 384 + 384, (d % 4) * 192:(d % 4) * 192 + 192]
            idle_raw_h.append(C.foot_anchor(cell)["bboxH"])
        cm = {"class_scale": class_scale, "idle_raw_h": idle_raw_h, "states": {}}
        for kind, plan in PLAN.items():
            seed = SEED / f"{cls}_ext_{kind}.png"
            img = C.Image.open(seed)
            keyed = C.key_green(img)
            assert keyed.shape[:2] == (1024, 1024), keyed.shape
            tpl_ext = template_ink_heights(ROOT / "templates" / f"base_{sex}_ext_{kind}_8x4.png", CELL_W, CELL_H, 4)
            for r, (state, amode, aclip) in enumerate(plan):
                sheet = np.zeros((768, 768, 4), dtype=np.uint8)
                sm = {"anchor_mode": amode, "allow_clip_cols": aclip, "dirs": []}
                for d in range(8):
                    cell = keyed[r * CELL_H:(r + 1) * CELL_H, d * CELL_W:(d + 1) * CELL_W].copy()
                    cell[..., :3] = C.despill(cell[..., :3])
                    gen_h = C.foot_anchor(cell)["bboxH"]
                    target_h = idle_raw_h[d] * (tpl_ext[(r, d)] / float(tpl_idle[(0, d)])) * (MAIN_S[cls] / EXT_S)
                    sc = target_h / float(gen_h)
                    placed, info = C.place_cell(cell, sc, allow_clip=aclip, anchor_mode=amode, max_width=0)
                    sheet[(d // 4) * 384:(d // 4) * 384 + 384, (d % 4) * 192:(d % 4) * 192 + 192] = placed
                    fa = C.foot_anchor(placed); ma = C.mass_anchor(placed)
                    al = placed[..., 3] > 24
                    bboxCx = (fa["bbox"][0] + fa["bbox"][2]) / 2.0
                    ax_ = bboxCx if amode == "bbox" else ma[0]
                    sm["dirs"].append({"d": d, "targetH": round(target_h, 1), "genH": gen_h, "place_scale": round(info["scale"], 4),
                                       "shrunk": info["shrunk"], "hRatio": round(fa["bboxH"] / target_h, 3),
                                       "bboxH": fa["bboxH"], "bbox": fa["bbox"], "anchorErr": round(ax_ - C.ANCHOR_X, 2),
                                       "bottom": fa["bottom"],
                                       "edgeL": int(al[:, 0].sum()), "edgeR": int(al[:, -1].sum()),
                                       "edgeT": int(al[0].sum()), "edgeB": int(al[-1].sum()),
                                       "clipCols": [info["clipL"], info["clipR"]]})
                sheet = C.enhance(sheet)
                (OUT / f"gm_merc_{cls}_{state}.rgba").write_bytes(sheet.tobytes())
                cm["states"][state] = sm
                print(f"[{cls}] {state}: hRatio={[d['hRatio'] for d in sm['dirs']]} bboxH={[d['bboxH'] for d in sm['dirs']]} shrunk={sum(1 for d in sm['dirs'] if d['shrunk'])} clips={[max(d['clipCols']) for d in sm['dirs']]}", flush=True)
        out["classes"][cls] = cm
    (ROOT / "ext_meta.json").write_text(json.dumps(out, indent=1), encoding="utf-8")
    print("DONE")


if __name__ == "__main__":
    main()
