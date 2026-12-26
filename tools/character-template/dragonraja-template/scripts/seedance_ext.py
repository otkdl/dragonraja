"""One-shot repaint for the EXTENDED states (run / hurt / die) on the native-body templates.

Per class, 2 jobs: seedance `run_hurt` (8 dirs x 4 rows) and `die` (8 dirs x 4 rows).
Inputs: [ext gender template, 2001 key-art style ref, 2001 class design ref]; 1k, 1:1.
Usage: python seedance_ext.py submit | poll --wait 240 | status
"""
import sys, json, pathlib, time, uuid, hashlib
sys.path.insert(0, str(pathlib.Path(__file__).parent))
import seedance_once as S

ROOT = S.ROOT; SEED = ROOT / "seeds"; TPL = ROOT / "templates"
STATE = SEED / "_ext_state.json"
SEX = S.SEX; CLASSES = S.CLASSES; MODEL = S.MODEL; REF2001 = S.REF2001
KINDS = ["run_hurt", "die"]
ROW_DESC = {
 "run_hurt": "(1) running stride A: leaning forward, running fast, one knee raised; (2) running stride B: opposite running stride; (3) hurt recoil: flinching backwards as if struck; (4) hurt deep recoil: stronger backward flinch.",
 "die": "(1) death fall 1: staggering and starting to collapse; (2) death fall 2: falling down; (3) death fall 3: nearly down; (4) death lying: lying flat on the ground, dead, body inside the cell.",
}
COMMON = """You are redrawing ONE complete extended character sprite template in a single pass (one image).
Image 1 is an 8-column x 4-row BODY & POSE TEMPLATE made from the game's default character mannequin (neutral grey body). KEEP ITS GRID EXACTLY: 8 columns = the 8 facing directions in this order: front (d0), front-right (d1), right (d2), back-right (d3), back (d4), back-left (d5), left (d6), front-left (d7). 4 rows from top to bottom = {rows}
Redraw EVERY ONE of the 32 cells of Image 1: preserve each cell's body placement, facing direction, pose, proportions, body scale, ground baseline and spacing as closely as possible; the new character must overlay the mannequin. Do not move, add, remove, mirror, crop or reorder cells. No grid lines, no borders, no text, no labels, no watermark.
Turn the mannequin into THIS class: {desc}. The SAME character as the main sheets: identical face, hairstyle, armour/costume, colours and weapon in every cell. Arms, legs, cloak and weapon follow the mannequin's pose in each cell.
Art style: match Image 2 (classic 2001 Dragon Raja key art) - beautiful semi-realistic dark-fantasy digital painting, refined pretty-realism adult faces, detailed armour/leather/cloth, warm ember-orange rim light and cool steel-blue shadows, rich saturated colours. NOT chibi, NOT cartoon.
Image 3 is ONLY a costume / character identity reference for this class; do NOT copy its grid, layout, poses or background - grid/body/poses come ONLY from Image 1.
Background: flat solid pure chroma green #00FF00 in every cell, completely empty, no gradient, no scenery, no ground shadow, no cast shadow. Each character fully inside its own cell, no overlapping between cells. For the lying death row keep the whole body (head, torso, legs, weapon) inside the cell."""


def load_state():
    return json.loads(STATE.read_text(encoding="utf-8")) if STATE.exists() else {}


def save_state(st):
    STATE.write_text(json.dumps(st, ensure_ascii=False, indent=2), encoding="utf-8")


def key(cls, kind):
    return f"{cls}:{kind}"


def submit(only=None):
    st = load_state(); main = json.loads((SEED / "_state.json").read_text(encoding="utf-8"))
    assets = dict(main.get("_assets", {}))
    # upload ext templates
    for sex in ("male", "female"):
        for kind in KINDS:
            k = f"ext_{sex}_{kind}"
            if k not in assets:
                assets[k] = S.upload(TPL / f"base_{sex}_ext_{kind}_8x4.png", k)
                print("UPLOAD", k, assets[k], flush=True)
    for cls in CLASSES:
        for kind in KINDS:
            k = key(cls, kind)
            if only and cls not in only:
                continue
            if k in st and st[k].get("task_id") and not st[k].get("failed"):
                print("SKIP", k, st[k].get("status")); continue
            prompt = COMMON.format(rows=ROW_DESC[kind], desc=S.DESCS[cls])
            params = {"metadata.resolution": "1k", "size": "1:1"}
            inputs = [{"asset_id": assets[f"ext_{SEX[cls]}_{kind}"], "kind": "image", "role": "reference"},
                      {"asset_id": REF2001, "kind": "image", "role": "reference"},
                      {"asset_id": assets[f"ref_{cls}"], "kind": "image", "role": "reference"}]
            try:
                est = S.tool("estimate_cost", {"model": MODEL, "prompt": prompt, "params": params, "inputs": inputs, "count": 1}).get("structuredContent", {})
                print("EST", k, json.dumps(est.get("cost", est), ensure_ascii=False)[:120], flush=True)
                gs = S.tool("generate_image", {"model": MODEL, "prompt": prompt, "params": params, "inputs": inputs, "count": 1,
                                               "idempotency_key": f"merctpl-ext-{cls}-{kind}-{uuid.uuid4().hex}"}).get("structuredContent", {})
                st[k] = {"task_id": gs.get("task_id", ""), "status": gs.get("status", "submitted"), "class": cls, "kind": kind, "created": int(time.time())}
                save_state(st); print("SUBMIT", k, st[k]["task_id"], st[k]["status"], flush=True)
            except Exception as e:
                print("SUBMIT-ERR", k, type(e).__name__, str(e)[:160], flush=True)
            time.sleep(0.4)


def poll(wait_s=240):
    st = load_state(); t0 = time.time()
    while True:
        pending = [k for k, v in st.items() if isinstance(v, dict) and v.get("task_id") and not v.get("done")]
        if not pending:
            print("ALL DONE", flush=True); return
        for k in pending:
            v = st[k]
            try:
                sc = S.tool("get_task", {"task_id": v["task_id"], "wait_seconds": 15}, retries=5, pause=1.5).get("structuredContent", {})
                status = sc.get("status") or sc.get("state") or "unknown"; v["status"] = status
                if status in ("succeeded", "completed", "success"):
                    outs = sc.get("outputs") or []
                    url = (outs[0].get("url", "") if outs else "") or sc.get("url", "")
                    dest = SEED / f"{v['class']}_ext_{v['kind']}.png"
                    n = S.download(url, dest) if url else 0
                    if n:
                        v.update({"done": True, "file": str(dest), "sha256": hashlib.sha256(dest.read_bytes()).hexdigest(), "url": url})
                        print("DONE", k, n, flush=True)
                    else:
                        print("DL-FAIL", k, url, flush=True)
                elif status in ("failed", "error", "cancelled"):
                    v["failed"] = True; v["done"] = True; print("FAILED", k, json.dumps(sc, ensure_ascii=False)[:200], flush=True)
                else:
                    print("POLL", k, status, flush=True)
            except Exception as e:
                print("POLL-ERR", k, type(e).__name__, str(e)[:80], flush=True)
            save_state(st)
        if all(v.get("done") for v in st.values() if isinstance(v, dict) and v.get("task_id")):
            print("ALL DONE", flush=True); return
        if time.time() - t0 > wait_s:
            print("WAIT-LIMIT", [k for k, v in st.items() if isinstance(v, dict) and v.get("task_id") and not v.get("done")], flush=True); return
        time.sleep(1.5)


def status():
    st = load_state()
    for k, v in st.items():
        if isinstance(v, dict):
            print(k, v.get("status"), "done" if v.get("done") else "pending")


if __name__ == "__main__":
    cmd = sys.argv[1] if len(sys.argv) > 1 else "status"
    if cmd == "submit":
        submit(sys.argv[2:] or None)
    elif cmd == "poll":
        poll(int(sys.argv[sys.argv.index("--wait") + 1]) if "--wait" in sys.argv else 240)
    else:
        status()
