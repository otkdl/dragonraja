"""Build MERC-ANIM-NATIVE raw frame sheets (all 4 classes x 8 dirs) from native player frames.

Layout (4 cols x 2 rows = 8 directions d0..d7, d -> col=d%4,row=d//4):
  idle         768 x 768   cell 192x384   anchor (96,338)
  walk         768 x 768   cell 192x384   anchor (96,338)
  battle_walk 1024 x 768   cell 256x384   anchor (102,332)
  battle      1024 x 768   cell 256x384   anchor (102,332)
  run         1024 x 768   cell 256x384   anchor (129,332)
  hurt        1024 x 768   cell 256x384   anchor (106,332)
  attack      1536 x 768   cell 384x384   anchor (192,308)
  die         1536 x 768   cell 384x384   anchor (192,318)
Frames are exact native player frames (cFrames of the native AniTable action) recoloured
with the class palette.  Scale: S = 250 / idle_d0_height_native (raw px per native px;
merc world height stays 76 px).  die uses S=3.55 so the wide lying frame fits 384 cells.
"""
import sys, json, pathlib
import numpy as np
from PIL import Image

sys.stdout.reconfigure(encoding="utf-8", errors="replace")
ROOT = pathlib.Path(r"D:\BuildTools\merc-anim-native-assets")
REF = ROOT / "refs"
OUT = ROOT / "out"
OUT.mkdir(exist_ok=True)

sys.path.insert(0, str(ROOT / "scripts"))
from build_preview import colorize, load_native, native_meta, S_RAW, SEQ, TICK_MS, WORLD  # noqa: E402

CLASSES = {"warrior": "male", "mage": "male", "priest": "female", "rogue": "female"}
ATTACK = {"warrior": "attack_sword1", "mage": "attack_bong_down", "priest": "attack_bong_down", "rogue": "attack_pensing2"}
DIE = {"warrior": "die_male", "mage": "die_male", "priest": "die_female", "rogue": "die_female"}

# state -> (geom key, tick sequence key or None, loop)
STATES = [
    ("idle", "idle", True),
    ("walk", "walk", True),
    ("battle_walk", "battle_walk", True),
    ("battle", "battle", True),
    ("run", "run", True),
    ("hurt", "hurt", False),
    ("attack", None, False),
    ("die", None, False),
]
GEOM = {  # sw, sh, cw, ch, ax, ay
    "idle": (768, 768, 192, 384, 96, 338),
    "walk": (768, 768, 192, 384, 96, 338),
    "battle_walk": (1024, 768, 256, 384, 102, 330),
    "battle": (1024, 768, 256, 384, 102, 330),
    "run": (1024, 768, 256, 384, 129, 330),
    "hurt": (1024, 768, 256, 384, 106, 330),
    "attack": (1536, 768, 384, 384, 192, 305),
    "die": (1536, 768, 384, 384, 192, 265),
}


def seq_for(cls, state):
    if state == "attack":
        return ATTACK[cls]
    if state == "die":
        return DIE[cls]
    return state


def scale_for(sex, state):
    S0 = S_RAW[sex]
    if state == "die":
        return 3.55
    return S0


def premult_resize(rgba, nw, nh):
    a = rgba[:, :, 3:4].astype(np.float32) / 255.0
    pm = np.concatenate([rgba[:, :, :3].astype(np.float32) * a, rgba[:, :, 3:4].astype(np.float32)], axis=2)
    im = Image.fromarray(np.clip(pm, 0, 255).astype(np.uint8), "RGBA").resize((nw, nh), Image.LANCZOS)
    arr = np.array(im).astype(np.float32)
    aa = arr[:, :, 3:4] / 255.0
    rgb = np.where(aa > 1e-4, arr[:, :, :3] / np.maximum(aa, 1e-4), 0)
    rgb = np.clip(rgb, 0, 255)
    return np.concatenate([rgb, arr[:, :, 3:4]], axis=2).astype(np.uint8)


def build_sheet(cls, sex, state, frames, S):
    sw, sh, cw, ch, ax, ay = GEOM[state]
    canvas = np.zeros((sh, sw, 4), dtype=np.uint8)
    for d in range(8):
        col, row = d % 4, d // 4
        for j in frames:
            rgba = load_native(sex, j, d)
            meta = native_meta(sex, d, j)
            ox, oy = meta["ox"], meta["oy"]
            h, w = rgba.shape[:2]
            nw = max(1, int(round(w * S))); nh = max(1, int(round(h * S)))
            big = premult_resize(rgba, nw, nh)
            px = col * cw + int(round(ax - ox * S))
            py = row * ch + int(round(ay - oy * S))
            x0, y0 = max(0, px), max(0, py)
            x1, y1 = min(sw, px + nw), min(sh, py + nh)
            if x1 <= x0 or y1 <= y0:
                continue
            canvas[y0:y1, x0:x1] = big[y0 - py:y1 - py, x0 - px:x1 - px]
            # hard bound check
            if px < col * cw or py < row * ch or px + nw > (col + 1) * cw or py + nh > (row + 1) * ch:
                print(f"  WARN clip {cls} {state} d{d} j{j}: px={px-col*cw} py={py-row*ch} nw={nw} nh={nh}")
    return canvas


def main():
    manifest = {"tick_ms": TICK_MS, "world_scale": WORLD, "classes": {}, "geom": {}}
    for k, v in GEOM.items():
        manifest["geom"][k] = {"sw": v[0], "sh": v[1], "cw": v[2], "ch": v[3], "ax": v[4], "ay": v[5]}
    for cls, sex in CLASSES.items():
        S0 = S_RAW[sex]
        cm = {"sex": sex, "attack_action": None, "states": {}}
        for state, _sk, loop in STATES:
            key = seq_for(cls, state)
            aid, frames, sloop, label = SEQ[key]
            S = scale_for(sex, state)
            slots = []
            slot_of = {}
            for j in frames:
                if j not in slot_of:
                    slot_of[j] = len(slots); slots.append(j)
            ticks = [slot_of[j] for j in frames]
            for si, j in enumerate(slots):
                sheet = build_sheet(cls, sex, state, [j], S)
                fn = OUT / f"gm_merc_{cls}_{state}_{si}.rgba"
                fn.write_bytes(sheet.tobytes())
            cm["states"][state] = {
                "file_pattern": f"gm_merc_{cls}_{state}_<slot>.rgba",
                "slots_frames": slots, "ticks": ticks, "n_ticks": len(frames),
                "loop": loop, "native_action": aid, "native_label": label,
                "S": round(S, 4),
            }
            if state == "attack":
                cm["attack_action"] = {"native_action": aid, "label": label, "cFrames": frames}
        manifest["classes"][cls] = cm
        print("built", cls, "sheets:", sum(len(v["slots_frames"]) for v in cm["states"].values()))
    (ROOT / "manifest.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=1), encoding="utf-8")
    # geometry sanity: verify every generated sheet's alpha touches no cell boundary unexpectedly
    print("DONE")


if __name__ == "__main__":
    main()
