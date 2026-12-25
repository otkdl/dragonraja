"""Generate santa-front-fix front-combat sheets.

Reads baseline gm_santa_v2_{idle,battle,attack1}.rgba from the shared gm-client
data (READ-ONLY), keeps the front design (= idle frame) as the base for the
front (direction 0) battle/attack1/attack2 frames, re-attaches the original
candy-cane arm assemblies, and writes new full 768x768 sheets where ONLY the
direction-0 cell differs. Directions 1..7 stay byte-identical to baseline.
"""
import os, shutil, hashlib, sys
from PIL import Image, ImageDraw

SRC = r"D:\DragonRajaGM\gm-client\data"
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "out")
WT = r"D:\Dragonraja-worktrees\fix-santa-front\服务端\Client\Debug"
BASE = os.path.join(HERE, "baseline")
W, H = 192, 384
SHEET = 768

def load432(name):
    raw = open(os.path.join(SRC, f"gm_santa_v2_{name}.rgba"), "rb").read()
    return Image.frombytes("RGBA", (SHEET, SHEET), raw)

def cell(im):
    return im.crop((0, 0, W, H))

def pm(pts):
    m = Image.new("L", (W, H), 0)
    ImageDraw.Draw(m).polygon(pts, fill=255)
    return m

def cut(im, pts):
    r = im.copy()
    r.putalpha(Image.composite(r.getchannel("A"), Image.new("L", (W, H), 0), pm(pts)))
    return r

def erase(im, pts):
    r = im.copy()
    r.putalpha(Image.composite(Image.new("L", (W, H), 0), r.getchannel("A"), pm(pts)))
    return r

def over(base, ov):
    r = base.copy(); r.alpha_composite(ov); return r

def shift(im, dx, dy):
    r = Image.new("RGBA", (W, H), (0, 0, 0, 0)); r.alpha_composite(im, (dx, dy)); return r

# ---- masks (all coordinates measured on the 192x384 direction-0 cell) ----
# Raised arm + candy cane from the old attack1 frame (windup).
A1_PTS = [(46,92),(52,62),(48,35),(102,35),(102,70),(88,78),(82,100),(72,125),(72,155),
          (72,198),(44,198),(20,182),(17,158),(21,126),(36,118)]
# Fighting arm + candy cane from the old battle frame (hook top-left, shaft across body).
BT_PTS = [(10,95),(64,95),(64,140),(56,150),(66,158),(80,160),(80,208),(84,228),
          (66,228),(60,214),(60,160),(52,152),(38,150),(18,142)]
BT_LOW = [(78,222),(104,222),(124,300),(126,314),(102,314),(92,295),(78,255)]

def build(verbose=True):
    idle = cell(load432("idle"))
    battle = cell(load432("battle"))
    atk1 = cell(load432("attack1"))

    BT = over(cut(battle, BT_PTS), cut(battle, BT_LOW))
    A1 = cut(atk1, A1_PTS)

    # Idle front body with the arm that is replaced by the combat arm erased.
    # (only the outer arm/cuff/glove, the torso silhouette remains)
    LARM = [(0,175),(36,175),(42,185),(48,197),(52,200),(52,274),(0,274)]
    RARM = [(156,175),(192,175),(192,273),(156,273)]
    idle_la = erase(idle, LARM)
    idle_ra = erase(idle, RARM)

    # battle stance: idle front design + original cane arm at his right side (screen left)
    bt = over(idle_la, shift(BT, -8, 0))
    # attack1 windup: idle front design + original raised cane arm (hook above the hat)
    a1 = over(idle_la, shift(A1, -23, -18))
    # attack2 strike: same cane arm, mirrored to the other hand and swung down/across
    btm = BT.transpose(Image.FLIP_LEFT_RIGHT)
    a2 = over(idle_ra, shift(btm, 8, 30))
    return {"battle": bt, "attack1": a1, "attack2": a2}

def main():
    os.makedirs(OUT, exist_ok=True)
    os.makedirs(BASE, exist_ok=True)
    for n in ("idle", "battle", "attack1", "attack2"):
        p = os.path.join(SRC, f"gm_santa_v2_{n}.rgba")
        b = os.path.join(BASE, f"gm_santa_v2_{n}.rgba")
        if not os.path.exists(b):
            shutil.copyfile(p, b)
    poses = build()
    for name, front in poses.items():
        sheet = load432(name)          # baseline full sheet (dirs 1..7 untouched)
        sheet.paste(front, (0, 0))
        raw = sheet.tobytes()
        assert len(raw) == 768 * 768 * 4, len(raw)
        out = os.path.join(OUT, f"gm_santa_v2_{name}.rgba")
        open(out, "wb").write(raw)
        if os.path.isdir(WT):
            shutil.copyfile(out, os.path.join(WT, f"gm_santa_v2_{name}.rgba"))
        print(name, "sha256", hashlib.sha256(raw).hexdigest().upper()[:16], "out", out)

if __name__ == "__main__":
    main()
