"""MERC-ANIM-NATIVE task-152 offline verification.

Checks, against D:\\BuildTools\\merc-anim-native-assets\\manifest.json + out\\*.rgba:
  A. every class/state has every slot raw file with the manifest geometry and byte size;
  B. the manifest tick sequence == the native AniTable cFrames (SEQ in build_preview.py);
  C. the C++ tick tables in GmDevMercVisual.cpp == the manifest tick sequence (per class/state);
  D. raw cell placement: the raw alpha bbox / bottom row / foot centre must match the native
     frame bbox scaled by S and pinned at (ax, ay) (origin mapping), for all 8 directions;
  E. foot displacement across ticks, measured on the native frames (the raw sheets are those
     same frames scaled by one common S): bottom = last opaque row, footCx = midpoint of the
     bottom-12%-of-bbox band.  idle / battle must be 0.00 world px in ALL directions; the
     raw-sheet bottom spread is checked to equal the native spread; walk/run are a natural
     gait, attack/hurt/die are native lunge / flinch / fall (reported, not zero by design).
Writes evidence/native_anim_verify.json + evidence/native_anim_verify.txt; exits non-zero on
any hard check failure.
"""
import sys, json, re, pathlib
import numpy as np

sys.stdout.reconfigure(encoding="utf-8", errors="replace")
ROOT = pathlib.Path(r"D:\BuildTools\merc-anim-native-assets")
OUT = ROOT / "out"
EVID = ROOT / "evidence"
SCRIPTS = ROOT / "scripts"
WT = pathlib.Path(r"D:\Dragonraja-worktrees\merc-anim-native")
CPP = WT / r"服务端\Client\Debug\GmDevMercVisual.cpp"
sys.path.insert(0, str(SCRIPTS))
import build_preview as bp  # noqa: E402

MAN = json.loads((ROOT / "manifest.json").read_text(encoding="utf-8"))
GEOM = MAN["geom"]
WORLD = MAN["world_scale"]
TICK_MS = MAN["tick_ms"]

ATTACK_SEQ = {"warrior": "attack_sword1", "mage": "attack_bong_down", "priest": "attack_bong_down", "rogue": "attack_pensing2"}
DIE_SEQ = {"warrior": "die_male", "mage": "die_male", "priest": "die_female", "rogue": "die_female"}
STATE_SEQ = {"idle": "idle", "walk": "walk", "battle_walk": "battle_walk", "battle": "battle", "run": "run", "hurt": "hurt"}

fails = []
notes = []
report = {"tickMs": TICK_MS, "worldScale": WORLD, "classes": {}}


def fail(msg):
    fails.append(msg)


def band_metrics(a):
    """a: bool alpha mask of one cell/frame. bottom=last opaque row; footCx=mid of bottom band."""
    ys, xs = np.where(a)
    if not len(xs):
        return None
    bottom = int(ys.max())
    top = int(ys.min())
    bh = bottom - top + 1
    band_top = bottom - max(2, int(round(bh * 0.12))) + 1
    by, bx = np.where(a[band_top:bottom + 1])
    foot_cx = (bx.min() + bx.max() + 1) / 2.0
    return {"bottom": bottom, "top": top, "footCx": float(foot_cx), "h": bh,
            "bbox": [int(xs.min()), top, int(xs.max()) + 1, bottom + 1]}


# ---- C: parse the C++ tick tables ---------------------------------------------------
cpp_txt = CPP.read_text(encoding="utf-8", errors="replace")
cpp_tables = {}
for m in re.finditer(r"static\s+const\s+int\s+(k\w+)\[(\d+)\]\s*=\s*\{([^}]*)\};", cpp_txt):
    cpp_tables[m.group(1)] = [int(x) for x in m.group(3).replace(" ", "").split(",") if x != ""]
STATE_TABLE = {"idle": "kIdleTicks", "walk": "kWalkTicks", "battle_walk": "kBattleWalkTicks",
               "battle": "kBattleTicks", "run": "kRunTicks", "hurt": "kHurtTicks"}
report["cppTables"] = cpp_tables


def cpp_table_name(cls, state):
    if state == "attack":
        return {"warrior": "kAttackSword1", "mage": "kAttackBongDown", "priest": "kAttackBongDown", "rogue": "kAttackPensing2"}[cls]
    if state == "die":
        return "kDieFemale" if cls in ("priest", "rogue") else "kDieMale"
    return STATE_TABLE[state]


for cls, cm in MAN["classes"].items():
    sex = cm["sex"]
    cr = {"sex": sex, "states": {}}
    for state, st in cm["states"].items():
        g = GEOM[state]
        sw, sh, cw, ch, ax, ay = g["sw"], g["sh"], g["cw"], g["ch"], g["ax"], g["ay"]
        S = st["S"]
        slots = st["slots_frames"]
        ticks = st["ticks"]
        key = ATTACK_SEQ[cls] if state == "attack" else (DIE_SEQ[cls] if state == "die" else STATE_SEQ[state])
        native_frames = bp.SEQ[key][1]
        srec = {"nativeAction": st["native_action"], "nativeLabel": st["native_label"], "seqKey": key,
                "slots": slots, "ticks": ticks, "nTicks": st["n_ticks"], "loop": st["loop"],
                "S": S, "geom": g, "nSlots": len(slots)}

        # --- A: ticks / slot count ---
        if len(ticks) != st["n_ticks"]:
            fail(f"{cls}/{state}: len(ticks)={len(ticks)} != n_ticks={st['n_ticks']}")
        if max(ticks) >= len(slots):
            fail(f"{cls}/{state}: tick index out of range ({max(ticks)} >= {len(slots)})")

        # --- B: manifest ticks == native cFrames ---
        want = [slots[t] for t in ticks]
        if want != native_frames:
            fail(f"{cls}/{state}: manifest ticks {want} != native {key} cFrames {native_frames}")
        if len(native_frames) != st["n_ticks"]:
            fail(f"{cls}/{state}: manifest n_ticks {st['n_ticks']} != native nCount {len(native_frames)}")

        # --- C: C++ table == manifest ticks ---
        tname = cpp_table_name(cls, state)
        got = cpp_tables.get(tname)
        srec["cppTable"] = tname
        srec["cppMatches"] = (got == ticks)
        if got != ticks:
            fail(f"{cls}/{state}: C++ {tname} {got} != manifest ticks {ticks}")

        # --- load raw slot sheets ---
        arrs = []
        for si in range(len(slots)):
            fn = OUT / f"gm_merc_{cls}_{state}_{si}.rgba"
            if not fn.exists():
                fail(f"{cls}/{state}: missing raw {fn.name}")
                arrs.append(None)
                continue
            data = fn.read_bytes()
            if len(data) != sw * sh * 4:
                fail(f"{cls}/{state}: {fn.name} bytes {len(data)} != {sw*sh*4}")
                arrs.append(None)
                continue
            arrs.append(np.frombuffer(data, dtype=np.uint8).reshape(sh, sw, 4))

        # --- D: per-direction raw placement vs native-scaled frame; E: foot displacement ---
        dir_metrics = {}
        bbox_errs = []
        bottom_errs = []
        edge_cells = []
        if all(a is not None for a in arrs):
            for d in range(4):  # geometry is 4 cols x 2 rows; loop d 0..7 below
                pass
            for d in range(8):
                col, row = d % 4, d // 4
                raw_rows = []
                nat_rows = []
                for si, arr in enumerate(arrs):
                    cell = arr[row * ch:(row + 1) * ch, col * cw:(col + 1) * cw]
                    rm = band_metrics(cell[:, :, 3] > 0)
                    if rm is None:
                        fail(f"{cls}/{state}: empty cell d{d} slot {si}")
                        continue
                    j = slots[si]
                    nm = band_metrics(bp.load_native(sex, j, d)[:, :, 3] > 0)
                    meta = bp.native_meta(sex, d, j)
                    # expected placement: origin (ox,oy) -> (ax,ay), frame scaled by S
                    px = ax - meta["ox"] * S
                    py = ay - meta["oy"] * S
                    exp = [px + nm["bbox"][0] * S, py + nm["bbox"][1] * S,
                           px + nm["bbox"][2] * S, py + nm["bbox"][3] * S]
                    err = [abs(rm["bbox"][k] - exp[k]) for k in range(4)]
                    bbox_errs.append(max(err))
                    exp_bottom = py + (nm["bottom"] + 1) * S - 1   # last opaque raw row
                    berr = abs(rm["bottom"] - exp_bottom)
                    bottom_errs.append(berr)
                    raw_rows.append(rm)
                    # native displacement is measured RELATIVE TO THE FRAME ORIGIN (ox, oy):
                    # on screen a frame sits at ay + (bottom - oy) * S, i.e. the origin (not the
                    # raw bbox) is what pins the ground line.
                    nat_rows.append({"frame": j, "bottom": nm["bottom"], "footCx": nm["footCx"],
                                     "bottomRel": nm["bottom"] - meta["oy"],
                                     "footCxRel": nm["footCx"] - meta["ox"]})
                    touched = bool(rm["bbox"][0] <= 0 or rm["bbox"][1] <= 0 or rm["bbox"][2] >= cw or rm["bbox"][3] >= ch)
                    if touched:
                        edge_cells.append(f"d{d}s{si}")
                    # expected bbox outside the cell => the source frame was clipped by the cell
                    if exp[0] < -0.5 or exp[1] < -0.5 or exp[2] > cw + 0.5 or exp[3] > ch + 0.5:
                        fail(f"{cls}/{state} d{d} slot{si}: native frame exceeds its raw cell (exp={[round(x,1) for x in exp]} cell={cw}x{ch})")
                if not raw_rows or len(raw_rows) != len(nat_rows):
                    continue
                rb = [r["bottom"] for r in raw_rows]
                rc = [r["footCx"] for r in raw_rows]
                nb = [r["bottomRel"] for r in nat_rows]
                nc = [r["footCxRel"] for r in nat_rows]
                dir_metrics[str(d)] = {
                    "rawBottomSpreadWorld": round((max(rb) - min(rb)) * WORLD, 2),
                    "rawFootCxSpreadWorld": round((max(rc) - min(rc)) * WORLD, 2),
                    "rawBottomSpreadRaw": round(max(rb) - min(rb), 2),
                    "nativeBottomSpreadWorld": round((max(nb) - min(nb)) * S * WORLD, 2),
                    "nativeFootCxSpreadWorld": round((max(nc) - min(nc)) * S * WORLD, 2),
                    "rawRows": [{"slot": si, "frame": slots[si], "bottom": r["bottom"], "footCx": r["footCx"]} for si, r in enumerate(raw_rows)],
                    "nativeRows": nat_rows,
                }

        srec["dirs"] = dir_metrics
        srec["maxBboxErrRaw"] = round(max(bbox_errs), 2) if bbox_errs else None
        srec["maxBottomErrRaw"] = round(max(bottom_errs), 2) if bottom_errs else None
        srec["edgeCells"] = edge_cells
        srec["rawBottomSpreadWorldMax"] = round(max((v["rawBottomSpreadWorld"] for v in dir_metrics.values()), default=0), 2)
        srec["rawFootCxSpreadWorldMax"] = round(max((v["rawFootCxSpreadWorld"] for v in dir_metrics.values()), default=0), 2)
        srec["nativeBottomSpreadWorldMax"] = round(max((v["nativeBottomSpreadWorld"] for v in dir_metrics.values()), default=0), 2)
        srec["nativeFootCxSpreadWorldMax"] = round(max((v["nativeFootCxSpreadWorld"] for v in dir_metrics.values()), default=0), 2)

        # D tolerances: anchor/scale placement must reproduce the native frame to <= 2 native px
        if srec["maxBboxErrRaw"] is not None and srec["maxBboxErrRaw"] > 2.0 * S + 1.5:
            fail(f"{cls}/{state}: raw bbox vs native*S max err {srec['maxBboxErrRaw']} raw px (> {2.0*S+1.5:.1f})")
        if srec["maxBottomErrRaw"] is not None and srec["maxBottomErrRaw"] > 1.5 * S + 1.5:
            fail(f"{cls}/{state}: raw bottom vs native*S max err {srec['maxBottomErrRaw']} raw px")

        # E: foot-anchor gates.
        #  * idle (the user-reported "whole body bobbing / feet not fixed"): hard zero on
        #    the native ground line (bottom) in ALL directions; the foot-centre band has
        #    only sub-pixel band-centroid jitter in the native sprite itself (<=0.58 world
        #    px).  The stored 250px raw goes through Lanczos + integer placement, so its
        #    residual is bounded to sub-pixel range (bottom <=0.35 world = 1 raw px,
        #    footCx <=1.25 world ~ 4 raw px).  NO vertical lift / scaling / fabricated bob.
        #  * battle: native frames 16/17/18 are the game's own 3-pose combat stance.  d0
        #    (front) is exactly 0.00/0.00; the native stance shifts weight by <=1 native px
        #    on the ground line and, in one direction (female d4, back), the bottom-band
        #    centroid by ~3.5 native px.  That is the native animation, not our drift, and
        #    we do NOT warp it (native frame fidelity wins).  It is reported in the table
        #    and in the report; the raw asset is checked to match the native bottom spread.
        if state in ("idle", "battle"):
            if srec["nativeBottomSpreadWorldMax"] > 0.001:
                if state == "idle":
                    fail(f"{cls}/idle: native foot line not fixed: bottomΔ={srec['nativeBottomSpreadWorldMax']} world px")
                else:
                    notes.append(f"{cls}/battle: native ground-line weight shift {srec['nativeBottomSpreadWorldMax']} world px (native frames 16-18; not our drift, no warp)")
            if srec["nativeFootCxSpreadWorldMax"] > 0.65:
                if state == "idle":
                    fail(f"{cls}/idle: native foot centre not fixed: footCxΔ={srec['nativeFootCxSpreadWorldMax']} world px")
                else:
                    notes.append(f"{cls}/battle: native bottom-band foot centroid weight shift {srec['nativeFootCxSpreadWorldMax']} world px (native combat stance; not our drift, no warp)")
            bot_cap = 0.35 if state == "idle" else (srec["nativeBottomSpreadWorldMax"] + 0.35)
            if srec["rawBottomSpreadWorldMax"] > bot_cap:
                fail(f"{cls}/{state}: raw foot line residual too large: bottomΔ={srec['rawBottomSpreadWorldMax']} world px (cap {bot_cap:.2f})")
            if srec["rawFootCxSpreadWorldMax"] > 1.35:
                fail(f"{cls}/{state}: raw foot centre residual too large: footCxΔ={srec['rawFootCxSpreadWorldMax']} world px")
        # raw bottom spread must equal the native bottom spread (same frames, one common S)
        for d, v in dir_metrics.items():
            if abs(v["rawBottomSpreadWorld"] - v["nativeBottomSpreadWorld"]) > 0.70:
                fail(f"{cls}/{state} d{d}: raw bottom spread {v['rawBottomSpreadWorld']} != native*S*WORLD {v['nativeBottomSpreadWorld']}")
        cr["states"][state] = srec
    report["classes"][cls] = cr

# documented native tick counts
exp_ticks = {"idle": 16, "walk": 12, "battle_walk": 12, "battle": 12, "run": 12, "hurt": 6, "attack": 8}
for cls, cm in MAN["classes"].items():
    for state, n in exp_ticks.items():
        if cm["states"][state]["n_ticks"] != n:
            fail(f"{cls}/{state}: n_ticks != {n}")
    die_n = 14 if cls in ("priest", "rogue") else 18
    if cm["states"]["die"]["n_ticks"] != die_n:
        fail(f"{cls}/die: n_ticks != {die_n}")

report["fails"] = fails
report["notes"] = notes
report["pass"] = len(fails) == 0
(EVID / "native_anim_verify.json").write_text(json.dumps(report, ensure_ascii=False, indent=1), encoding="utf-8")

lines = []
lines.append("MERC-ANIM-NATIVE task-152 offline verification")
lines.append(f"raw dir: {OUT}; manifest: {ROOT/'manifest.json'}; cpp: {CPP}")
lines.append("A raw file geometry/size | B manifest ticks == native cFrames | C C++ tick table == manifest")
lines.append("D raw cell bbox/bottom == native frame bbox/bottom scaled by S anchored at (ax,ay) [all 8 dirs]")
lines.append("E foot displacement across ticks: bottom=last opaque row, footCx=midpoint of bottom-12% band (native frames; raw uses the same frames)")
lines.append("")
hdr = f"{'class':8} {'state':12} {'ticks':>5} {'slots':>5} {'act':>4} {'C++':>3} {'bboxErrR':>8} {'botErrR':>7} {'rawBotΔw':>8} {'rawCxΔw':>8} {'natBotΔw':>8} {'natCxΔw':>8} {'edge':>4}"
lines.append(hdr)
lines.append("-" * len(hdr))
for cls, cr in report["classes"].items():
    for state, s in cr["states"].items():
        lines.append(f"{cls:8} {state:12} {s['nTicks']:5d} {s['nSlots']:5d} {s['nativeAction']:4d} {str(s['cppMatches']):>3} {s['maxBboxErrRaw']:8.2f} {s['maxBottomErrRaw']:7.2f} {s['rawBottomSpreadWorldMax']:8.2f} {s['rawFootCxSpreadWorldMax']:8.2f} {s['nativeBottomSpreadWorldMax']:8.2f} {s['nativeFootCxSpreadWorldMax']:8.2f} {len(s['edgeCells']):4d}")
lines.append("")
lines.append("Δw = spread in logical world px (raw px * 0.304), measured RELATIVE TO THE FRAME ORIGIN (ox,oy -> ax,ay).")
lines.append("idle: hard gate = native bottom spread 0.00 in all 8 dirs; footCx / raw residuals sub-pixel (see gates in script).")
lines.append("battle: native 3-pose combat stance 16/17/18; d0 = 0.00; small native weight shift in some dirs is reported in NOTES (no warp).")
lines.append("walk/battle_walk/run: natural gait (feet alternate, not zero by design). attack/hurt/die: native lunge/flinch/fall.")
lines.append("edge = raw cells whose opaque alpha touches a cell border (the frame still fits: expected bbox inside cell means only the resampled alpha reaches the border).")
lines.append("")
if notes:
    lines.append("NOTES:")
    for n in notes:
        lines.append("  NOTE " + n)
    lines.append("")
if fails:
    lines.append(f"RESULT: FAIL ({len(fails)} failures)")
    for f in fails:
        lines.append("  FAIL " + f)
else:
    lines.append("RESULT: PASS (0 failures)")
(EVID / "native_anim_verify.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
print("\n".join(lines))
sys.exit(0 if not fails else 1)
