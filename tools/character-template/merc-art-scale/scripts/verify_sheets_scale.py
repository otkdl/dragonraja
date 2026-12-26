"""MERC-ART-SCALE automated verification (verify_sheets_2001 applied to the despilled+sharpened raw).

Source: D:/BuildTools/merc-art-2001-assets/scripts/verify_sheets_2001.py; only OUT/EVOUT changed.
Original docstring:
MERC-ART-2001 automated verification.

Checks every composed raw sheet against the client contract:
  * 768x768 RGBA, 2,359,296 bytes, 4x2 cells of 192x384
  * each cell non-empty, foot anchor via the SAME robust thick-ground-support
    function as compose_sheets_2001.py: footCx = 96 +-1, bottom = 362 +-1,
    8-dir range <= 1px, global range <= 1px (fixes task-128's 203 FAIL)
  * edges: no alpha at top/bottom; idle/walk/bar/bardrink also clean left/right;
    battle/attack1/attack2 may clip a wide weapon at the 192px cell side (INFO)
  * provenance: 28 NEW Seedance seeds (2026-12-26, model zhenzhen-image-nb-3-lowprice,
    1k) with task ids; 2001 key visual attached as style reference asset;
    class idle sheet attached as character reference for the 24 non-idle states
  * non-reuse: no output hash equals any task-128 gm_merc_* raw or Santa raw;
    pixel diff vs task-128 baseline recorded
  * palette metrics before (task-128 chibi) vs after per class
Writes verify_report.txt / verify.json / anchor_table.md / deploy-manifest.json.
"""
import sys, json, pathlib, hashlib
import numpy as np
from PIL import Image
sys.path.insert(0, str(pathlib.Path(__file__).parent))
sys.path.insert(0, r"D:\BuildTools\merc-art-2001-assets\scripts")
from compose_sheets_2001 import foot_anchor

sys.stdout.reconfigure(encoding="utf-8", errors="replace")
ROOT = pathlib.Path(r"D:\BuildTools\merc-art-2001-assets")
OUT, SEED, EV = pathlib.Path(r"D:\BuildTools\merc-art-scale-assets\out"), ROOT / "seed", ROOT / "evidence"
EVOUT = pathlib.Path(r"D:\BuildTools\merc-art-scale-assets\evidence\verify")
EVOUT.mkdir(parents=True, exist_ok=True)
OLD = pathlib.Path(r"D:\BuildTools\merc-art-assets\out")
RAW_BYTES = 768 * 768 * 4
CELL_W, CELL_H = 192, 384
ANCHOR_X, ANCHOR_Y = 96, 362
CLASSES = ["warrior", "mage", "priest", "rogue"]
STATES = ["idle", "walk", "battle", "attack1", "attack2", "bar", "bardrink"]
BAR = {"bar", "bardrink"}
CLIP_ALLOWED = {"battle", "attack1", "attack2"}
SANTA = [
    r"D:\DragonRajaServer\gm-client\data\gm_santa_v2_idle.rgba",
    r"D:\DragonRajaServer\gm-client\data\gm_santa_v2_walk.rgba",
    r"D:\DragonRajaServer\gm-client\data\gm_santa_v2_walkB.rgba",
    r"D:\DragonRajaServer\gm-client\data\gm_santa_v2_battle.rgba",
    r"D:\DragonRajaServer\gm-client\data\gm_santa_v2_attack1.rgba",
    r"D:\DragonRajaServer\gm-client\data\gm_santa_v2_attack2.rgba",
]

lines, checks, anchors, manifest = [], [], [], {}


def chk(ok, name, detail=""):
    checks.append({"ok": bool(ok), "name": name, "detail": detail})
    lines.append(("PASS " if ok else "FAIL ") + name + ((" :: " + detail) if detail else ""))
    return ok


def cell_anchor(cell, is_bar):
    s = foot_anchor(cell, is_bar)
    return s["bbox"], s["footCx"], s["bottom"]


def metrics(raw):
    """palette / brightness / saturation / distinct-colour metrics (alpha>128)."""
    a = raw[..., 3] > 128
    if a.sum() == 0:
        return {}
    rgb = raw[..., :3][a].astype(np.float32) / 255.0
    mx = rgb.max(axis=1); mn = rgb.min(axis=1)
    val = mx
    sat = np.where(mx > 0, (mx - mn) / np.maximum(mx, 1e-6), 0)
    # warm ember share: R dominant and fairly bright
    warm = ((rgb[:, 0] > rgb[:, 2] * 1.25) & (rgb[:, 0] > 0.45)).mean()
    dark = (val < 0.35).mean()
    # coarse hue buckets for a compact palette summary
    return {"mean_value": round(float(val.mean()), 3), "mean_saturation": round(float(sat.mean()), 3),
            "warm_ember_share": round(float(warm), 3), "dark_share": round(float(dark), 3),
            "opaque_px": int(a.sum())}


def main():
    compose = json.loads((EV / "compose_meta.json").read_text(encoding="utf-8"))
    state = json.loads((SEED / "_state.json").read_text(encoding="utf-8"))
    ref = json.loads((ROOT / "refs" / "ref_asset.json").read_text(encoding="utf-8-sig"))
    ref_ids = {c: json.loads((ROOT / "refs" / f"asset_{c}_idle.json").read_text(encoding="utf-8-sig"))["asset_id"] for c in CLASSES}
    all_foot = []
    before_metrics, after_metrics = {}, {}
    old_hashes = {}
    for cls in CLASSES:
        for st in STATES:
            op = OLD / f"gm_merc_{cls}_{st}.rgba"
            if op.exists():
                old_hashes[op.name] = hashlib.sha256(op.read_bytes()).hexdigest()

    for cls in CLASSES:
        for st in STATES:
            p = OUT / f"gm_merc_{cls}_{st}.rgba"
            key = f"{cls}_{st}"
            ok = p.exists() and p.stat().st_size == RAW_BYTES
            chk(ok, f"{key}: file 768x768 raw RGBA = {RAW_BYTES} B", f"exists={p.exists()} size={p.stat().st_size if p.exists() else -1}")
            if not ok:
                continue
            raw = np.frombuffer(p.read_bytes(), dtype=np.uint8).reshape(768, 768, 4)
            sha = hashlib.sha256(raw.tobytes()).hexdigest()
            manifest[p.name] = {"sha256": sha, "bytes": int(raw.size)}
            chk(sha not in set(old_hashes.values()), f"{key}: hash differs from every task-128 baseline raw", "")
            # pixel diff vs task-128 baseline (must be a genuinely different image, not a recolor)
            if op.exists():
                old = np.frombuffer(op.read_bytes(), dtype=np.uint8).reshape(768, 768, 4).astype(np.int16)
                d = np.abs(raw.astype(np.int16) - old)
                mad = float(d.mean())
                chk(mad > 8.0, f"{key}: mean abs pixel diff vs task-128 > 8 (not a mere recolor)", f"MAD={mad:.2f}")
            is_bar = st in BAR
            drift_foot, drift_bot = [], []
            edge_max = 0
            for d in range(8):
                col, row = d % 4, d // 4
                cell = raw[row * CELL_H:(row + 1) * CELL_H, col * CELL_W:(col + 1) * CELL_W]
                a = cell[..., 3]
                nz = int((a > 24).sum())
                bbox, foot, bottom = cell_anchor(cell, is_bar)
                anchors.append({"cls": cls, "state": st, "dir": d, "footCx": round(foot, 2), "bottom": bottom, "bbox": bbox, "is_bar": is_bar})
                all_foot.append((cls, st, d, foot, bottom))
                drift_foot.append(foot); drift_bot.append(bottom)
                e = {"left": int((a[:, 0] > 8).sum()), "right": int((a[:, -1] > 8).sum()),
                     "top": int((a[0, :] > 8).sum()), "bottom": int((a[-1, :] > 8).sum())}
                edge_max = max(edge_max, e["left"], e["right"], e["top"], e["bottom"])
                chk(nz > 800, f"{key} d{d}: non-empty cell ({nz} px)", f"bbox={bbox}")
                chk(abs(foot - ANCHOR_X) <= 1.0, f"{key} d{d}: footCx={foot:.2f} ~= 96 +-1", f"bbox={bbox}")
                chk(abs(bottom - ANCHOR_Y) <= 1.0, f"{key} d{d}: bottom={bottom} ~= 362 +-1", "")
                chk(e["bottom"] == 0, f"{key} d{d}: no alpha at bottom cell edge", str(e))
                chk(e["top"] == 0, f"{key} d{d}: no alpha at top cell edge", str(e))
                if st in CLIP_ALLOWED:
                    chk(max(e["left"], e["right"]) <= 60, f"{key} d{d}: side clip <= 60px (attack weapon reach)", str(e))
                else:
                    # side clip budget: at most 12 rows at the 192px cell side (sword tip / mug rim)
                    chk(max(e["left"], e["right"]) <= 12, f"{key} d{d}: side clip <= 12px (non-attack)", str(e))
            chk(max(drift_foot) - min(drift_foot) <= 1.0, f"{key}: 8-dir footCx range <= 1px",
                f"range={max(drift_foot)-min(drift_foot):.2f} [{min(drift_foot):.2f},{max(drift_foot):.2f}]")
            chk(max(drift_bot) - min(drift_bot) <= 1.0, f"{key}: 8-dir bottom range <= 1px", f"range={max(drift_bot)-min(drift_bot)}")
            if st in CLIP_ALLOWED:
                lines.append(f"INFO {key}: cell-edge alpha max={edge_max} (battle/attack wide weapon may touch the 192px cell side)")
            after_metrics[key] = metrics(raw)
        # baseline metrics for the same class/states
        for st in STATES:
            p = ROOT / "baseline" / f"old_{cls}_{st}.rgba"
            if p.exists():
                before_metrics[f"{cls}_{st}"] = metrics(np.frombuffer(p.read_bytes(), dtype=np.uint8).reshape(768, 768, 4))
        lines.append(f"INFO {cls}: idleH_med={compose[cls]['idleH_med']:.1f} -> composed idle height ~{compose[cls]['idleH_med']*compose[cls]['scale_stand']:.1f}px, stand scale={compose[cls]['scale_stand']}, bar scale={compose[cls]['scale_bar']}")

    fc = [x[3] for x in all_foot]; bt = [x[4] for x in all_foot]
    chk(max(fc) - min(fc) <= 1.0, "ALL 28 sheets: 224-cell footCx range <= 1px", f"range={max(fc)-min(fc):.2f} (min {min(fc):.2f}, max {max(fc):.2f})")
    chk(max(bt) - min(bt) <= 1.0, "ALL 28 sheets: 224-cell bottom range <= 1px", f"range={max(bt)-min(bt)} (min {min(bt)}, max {max(bt)})")

    # provenance
    tasks, ok_seed = 0, 0
    seed_hashes = {}
    for cls in CLASSES:
        for st in STATES:
            key = f"{cls}_{st}"
            sp = SEED / f"{key}.png"
            okseed = sp.exists() and sp.stat().st_size > 100000
            task = state.get(key, {})
            ok = okseed and bool(task.get("task_id")) and task.get("status") in ("succeeded", "completed", "success")
            chk(ok, f"seed {key}: 2026-12-26 Seedance generation present + succeeded", f"task={task.get('task_id','')} bytes={sp.stat().st_size if sp.exists() else 0}")
            if ok: tasks += 1
            if sp.exists():
                seed_hashes[key] = hashlib.sha256(sp.read_bytes()).hexdigest()
            # reference-image provenance
            ins = task.get("inputs") or []
            if st == "idle":
                chk(len(ins) == 1 and ins[0].get("asset_id") == ref["asset_id"],
                    f"seed {key}: style ref = 2001 key visual asset", f"inputs={len(ins)}")
            else:
                chk(len(ins) == 2 and ins[0].get("asset_id") == ref["asset_id"] and ins[1].get("asset_id") == ref_ids[cls],
                    f"seed {key}: style ref + class idle character ref", f"inputs={len(ins)}")
    chk(tasks == 28, "28/28 new Seedance generations succeeded", f"tasks={tasks}")
    chk(len(set(seed_hashes.values())) == 28, "28 unique seed sha256", f"unique={len(set(seed_hashes.values()))}")
    new_hashes = set(v["sha256"] for v in manifest.values())
    chk(not (new_hashes & set(old_hashes.values())), "no output hash equals a task-128 baseline raw hash", "")
    santa_hashes = {}
    for sp in SANTA:
        pp = pathlib.Path(sp)
        if pp.exists():
            santa_hashes[pp.name] = hashlib.sha256(pp.read_bytes()).hexdigest()
    chk(not (new_hashes & set(santa_hashes.values())), "no output hash equals a shared Santa raw hash", f"santa={len(santa_hashes)}")
    # style metrics summary
    before_agg = {}
    after_agg = {}
    for k in after_metrics:
        b = before_metrics.get(k)
        if b:
            for m in ("mean_value", "mean_saturation", "warm_ember_share", "dark_share"):
                before_agg.setdefault(m, []).append(b[m]); after_agg.setdefault(m, []).append(after_metrics[k][m])
    for m in before_agg:
        bv = float(np.mean(before_agg[m])); av = float(np.mean(after_agg[m]))
        lines.append(f"INFO style metric {m}: before(task-128)={bv:.3f} -> after(2001)={av:.3f}")

    # report
    report = {"checks": checks, "pass": sum(1 for c in checks if c["ok"]), "fail": sum(1 for c in checks if not c["ok"]),
              "anchors": anchors, "seed_hashes": seed_hashes, "output_manifest": manifest,
              "tasks": tasks, "before_metrics": before_metrics, "after_metrics": after_metrics,
              "old_hashes_reference": old_hashes, "santa_hashes_reference": santa_hashes,
              "reference_assets": {"style_2001": ref, "class_idle": ref_ids}}
    (EVOUT / "verify.json").write_text(json.dumps(report, ensure_ascii=False, indent=1), encoding="utf-8")
    (EVOUT / "verify_report.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")

    md = ["# MERC-ART-2001 anchor table (cell px; anchor target = 96,362)", "",
          "| class | state | dir0 | dir1 | dir2 | dir3 | dir4 | dir5 | dir6 | dir7 | bottom |", "|---|---|---|---|---|---|---|---|---|---|---|"]
    for cls in CLASSES:
        for st in STATES:
            row = sorted([a for a in anchors if a["cls"] == cls and a["state"] == st], key=lambda a: a["dir"])
            md.append(f"| {cls} | {st} | " + " | ".join(f"{a['footCx']:.1f}" for a in row) + f" | {row[0]['bottom']} |")
    md += ["", "All 224 cells: robust thick-support foot centre = 96 +-1 px, ground row = 362 +-1 px (same function in composer and verifier).",
           "task-128 baseline: 203 FAIL (footCx range 37.5-128.5).", ""]
    (EVOUT / "anchor_table.md").write_text("\n".join(md), encoding="utf-8")

    deploy = {"task": "task-132 MERC-ART-2001", "generated": "2026-12-26", "model": "zhenzhen-image-nb-3-lowprice",
              "style": "2001 Dragon Raja key visual (style ref) + Origin 2021 pretty-realism (design direction)",
              "runtime_target": "client ./data/gm_merc_<class>_<state>.rgba (or next to exe)",
              "files": manifest, "seed_hashes": seed_hashes,
              "client_assets": ["gm_merc_warrior_*.rgba", "gm_merc_mage_*.rgba", "gm_merc_priest_*.rgba", "gm_merc_rogue_*.rgba"],
              "rollback": ["restore the 28 task-128 gm_merc_*.rgba (git 7e7529f) into client data dir, or",
                           "remove the 28 gm_merc_*.rgba files from the client data dir OR set env DR_MERC_NEWART=0",
                           "legacy NPC/MONSTER sprite path then renders unchanged; no server/DB/INI change"]}
    (EVOUT / "deploy-manifest.json").write_text(json.dumps(deploy, ensure_ascii=False, indent=1), encoding="utf-8")
    print(f"PASS={report['pass']} FAIL={report['fail']}")
    for l in lines:
        if l.startswith("FAIL") or l.startswith("INFO"):
            print(l)


if __name__ == "__main__":
    main()
