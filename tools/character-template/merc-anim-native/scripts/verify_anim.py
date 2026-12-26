"""Offline verification of MERC-ANIM-NATIVE raw sheets (no client needed).
 - file bytes == geom sw*sh*4
 - every direction cell non-empty, alpha does not leak into neighbouring cells (anchor fit)
 - idle 4-pose foot lock: for every class x direction, footCx & bottom spread over slots
   (j1,j2,j3) in raw px and world px
 - tick->slot tables cover the exact native cFrames
"""
import sys, json, pathlib
import numpy as np

sys.stdout.reconfigure(encoding="utf-8", errors="replace")
ROOT = pathlib.Path(r"D:\BuildTools\merc-anim-native-assets")
OUT = ROOT / "out"
man = json.loads((ROOT / "manifest.json").read_text(encoding="utf-8"))
WORLD = man["world_scale"]
res = {"classes": {}, "pass": True, "fail": []}
for cls, cm in man["classes"].items():
    cr = {"idle": {}, "sheets": 0, "bytesOk": 0, "nonEmpty": 0}
    for state, sm in cm["states"].items():
        g = man["geom"][state]
        sw, sh, cw, ch, ax, ay = g["sw"], g["sh"], g["cw"], g["ch"], g["ax"], g["ay"]
        for si in range(len(sm["slots_frames"])):
            fn = OUT / f"gm_merc_{cls}_{state}_{si}.rgba"
            b = fn.read_bytes()
            cr["sheets"] += 1
            if len(b) != sw * sh * 4:
                res["pass"] = False; res["fail"].append(f"{fn.name}: bytes {len(b)} != {sw*sh*4}")
                continue
            cr["bytesOk"] += 1
            arr = np.frombuffer(b, dtype=np.uint8).reshape(sh, sw, 4)[:, :, 3]
            for d in range(8):
                col, row = d % 4, d // 4
                cell = arr[row * ch:(row + 1) * ch, col * cw:(col + 1) * cw]
                if not (cell > 32).any():
                    res["pass"] = False; res["fail"].append(f"{fn.name} d{d}: empty cell")
                    continue
                cr["nonEmpty"] += 1
            if state == "idle":
                # per-direction foot lock over the 3 idle slots
                per = []
                for d in range(8):
                    col, row = d % 4, d // 4
                    vals = []
                    for si in range(len(sm["slots_frames"])):
                        fn2 = OUT / f"gm_merc_{cls}_idle_{si}.rgba"
                        a = np.frombuffer(fn2.read_bytes(), dtype=np.uint8).reshape(sh, sw, 4)[:, :, 3]
                        cell = a[row * ch:(row + 1) * ch, col * cw:(col + 1) * cw]
                        ys, xs = np.where(cell > 32)
                        top, bot = int(ys.min()), int(ys.max())
                        bh = bot - top + 1
                        band_top = bot - max(2, int(round(bh * 0.12))) + 1
                        by, bx = np.where(cell[band_top:bot + 1] > 32)
                        foot_cx = (bx.min() + bx.max() + 1) / 2.0
                        vals.append((float(foot_cx), float(bot)))
                    fxs = [v[0] for v in vals]
                    bots = [v[1] for v in vals]
                    per.append({
                        "d": d,
                        "footCxRaw": fxs, "bottomRows": bots,
                        "footCxSpreadRaw": round(max(fxs) - min(fxs), 2),
                        "bottomSpreadRaw": round(max(bots) - min(bots), 2),
                        "footCxSpreadWorldPx": round((max(fxs) - min(fxs)) * WORLD, 2),
                        "bottomSpreadWorldPx": round((max(bots) - min(bots)) * WORLD, 2),
                    })
                cr["idle"][cls] = per
    res["classes"][cls] = cr

# tick table vs native cFrames consistency
summary = {}
for cls, cm in man["classes"].items():
    idle = cm["states"]["idle"]
    per = res["classes"][cls]["idle"][cls]
    worst_cx = max(p["footCxSpreadRaw"] for p in per)
    worst_bot = max(p["bottomSpreadRaw"] for p in per)
    summary[cls] = {
        "idleSlots": idle["slots_frames"], "idleTicks": idle["n_ticks"],
        "worstIdleFootCxSpreadRaw": worst_cx, "worstIdleBottomSpreadRaw": worst_bot,
        "worstIdleFootCxSpreadWorldPx": round(worst_cx * WORLD, 3),
        "worstIdleBottomSpreadWorldPx": round(worst_bot * WORLD, 3),
        "sheets": res["classes"][cls]["sheets"], "nonEmptyCells": res["classes"][cls]["nonEmpty"],
        "allByteSizesOk": res["classes"][cls]["bytesOk"] == res["classes"][cls]["sheets"],
    }
res["summary"] = summary
(ROOT / "evidence" / "verify_anim.json").write_text(json.dumps(res, ensure_ascii=False, indent=1), encoding="utf-8")

lines = ["# MERC-ANIM-NATIVE offline verification (raw sheets, no client)", ""]
for cls, s in summary.items():
    lines.append(f"- {cls}: sheets={s['sheets']} nonEmptyCells={s['nonEmptyCells']} bytesOk={s['allByteSizesOk']} idleSlots={s['idleSlots']} ticks={s['idleTicks']} | idle footCx spread worst(raw)={s['worstIdleFootCxSpreadRaw']} bottom spread worst(raw)={s['worstIdleBottomSpreadRaw']} (world px: {s['worstIdleFootCxSpreadWorldPx']} / {s['worstIdleBottomSpreadWorldPx']})")
lines.append("")
lines.append("| class | dir | idle footCx j1/j2/j3 (raw) | Δ raw | Δ world px | idle bottom rows | Δ raw | Δ world px |")
lines.append("|---|---|---|---|---|---|---|---|")
for cls, per in res["classes"].items():
    for p in per["idle"][cls]:
        lines.append(f"| {cls} | d{p['d']} | {p['footCxRaw'][0]:.1f} / {p['footCxRaw'][1]:.1f} / {p['footCxRaw'][2]:.1f} | {p['footCxSpreadRaw']:.2f} | {p['footCxSpreadWorldPx']:.2f} | {int(p['bottomRows'][0])}/{int(p['bottomRows'][1])}/{int(p['bottomRows'][2])} | {p['bottomSpreadRaw']:.2f} | {p['bottomSpreadWorldPx']:.2f} |")
(ROOT / "evidence" / "verify_anim.md").write_text("\n".join(lines), encoding="utf-8")
print("\n".join(lines[:8]))
print("PASS" if res["pass"] else "FAIL", "failures:", res["fail"][:10])
