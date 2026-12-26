"""One-shot gender-template repaint runner (Seedance zhenzhen-image-nb-3-lowprice, 1k, 1:1).

For each class: input = [gender body template 8dir x 6state] + [2001 key-art style ref] + [2001 class design ref]
Output: seeds/<cls>_once.png (1024x1024), then keyed / cut into 8dir x 6state cells by cut_once.py.

Usage:
  python seedance_once.py submit [warrior mage priest rogue]
  python seedance_once.py poll --wait 300
  python seedance_once.py status
"""
import sys, json, pathlib, re, urllib.request, time, uuid, subprocess, hashlib
sys.stdout.reconfigure(encoding="utf-8", errors="replace")
ROOT = pathlib.Path(r"D:\BuildTools\merc-art-template-assets")
SEED = ROOT / "seeds"; SEED.mkdir(parents=True, exist_ok=True)
EVID = ROOT / "evidence"; EVID.mkdir(parents=True, exist_ok=True)
STATE = SEED / "_state.json"
CRED = pathlib.Path(r"C:\Users\DELL\.dsh\.credentials.yaml").read_text(encoding="utf-8", errors="ignore")
TOKEN = re.search(r"^\s*SEEDANCE_MCP_TOKEN:\s*(.+?)\s*$", CRED, re.M).group(1).strip().strip("\"'")
MODEL = "zhenzhen-image-nb-3-lowprice"
REF2001 = json.loads(pathlib.Path(r"D:\BuildTools\merc-art-2001-assets\refs\ref_asset.json").read_text(encoding="utf-8-sig"))["asset_id"]
CNT = [0]
CLASSES = ["warrior", "mage", "priest", "rogue"]
SEX = {"warrior": "male", "mage": "male", "priest": "female", "rogue": "female"}

DESCS = {
 "warrior": ("a young adult male sellsword with short tousled golden-brown hair and a handsome determined mature face, wearing heavy dark steel plate armour with aged bronze pauldrons and trim, a dark crimson sash and tattered dark-red half-cape, armoured forearms, and a wide steel greatsword with a bronze crossguard held in his hand; steel grey + aged bronze + dark crimson palette"),
 "mage": ("a tall elegant elven-featured male battle-mage with long flowing silver-white hair and a sharp handsome mature face, wearing earth-bronze scale mail under a weathered bronze-and-olive high-collared travelling robe/cloak with dull gold clasps, an ornate bronze staff crowned with a jagged glowing cold-cyan crystal held in his hand, a faint cold blue arcane glow around the free hand; bronze + earthy olive + cold cyan palette"),
 "priest": ("a serene adult human priestess with dark brown hair under a deep forest-green hood, a gentle beautiful mature face, wearing a flowing ivory-white linen robe with olive-green and antique-gold embroidery, a moss-green hooded mantle over her shoulders, a dull gold pectoral pendant and a leather belt, holding a slender bronze holy staff crowned with a pale-gold lotus lantern in her hand (no halo, no wings); ivory + forest olive + pale antique gold palette"),
 "rogue": ("a slender adult female thief with long straight silver-white hair and a cool beautiful mature face, wearing a fitted black leather corset and black leather trousers with straps, an open burnt-orange suede short jacket with rolled sleeves, black leather gloves and high boots, a dark leather hood/cowl at her back, and a pair of narrow curved steel daggers (one in each hand); black leather + burnt ember-orange + silver steel palette"),
}

COMMON = """You are redrawing ONE complete character sprite template in a single pass (one image).
Image 1 is an 8-column x 6-row BODY & POSE TEMPLATE made from the game's default character mannequin (neutral grey body). KEEP ITS GRID EXACTLY: 8 columns = the 8 facing directions in this order: front (d0), front-right (d1), right (d2), back-right (d3), back (d4), back-left (d5), left (d6), front-left (d7). 6 rows from top to bottom = (row 1) standing idle, (row 2) walking mid-stride, (row 3) battle-ready stance, (row 4) attack windup, (row 5) attack strike, (row 6) sitting relaxed on a tavern stool. Redraw EVERY ONE of the 48 cells of Image 1: preserve each cell's body placement, facing direction, pose, limb positions, proportions, body scale, ground baseline and spacing as closely as possible; the new character must overlay the mannequin. Do not move, add, remove, mirror, crop or reorder cells. No grid lines, no borders, no text, no labels, no watermark.
Turn the mannequin into THIS class: {desc}. The SAME character in all 48 cells: identical face, hairstyle, armour/costume, colours and weapon in every cell; keep the costume design consistent across all rows and directions. In row 6 the character sits on a simple round three-legged wooden tavern stool (the stool is part of the drawing), both boots visible, holding the class weapon or resting hands naturally, and the seated body keeps the same body scale as the standing rows.
Art style: match Image 2 (classic 2001 Dragon Raja key art) - beautiful semi-realistic dark-fantasy digital painting, refined handsome/beautiful pretty-realism adult faces, finely detailed armour plates / leather grain / woven cloth, warm ember-orange rim light and cool steel-blue shadows, rich saturated colours, crisp readable silhouette at small size. NOT chibi, NOT cartoon, NOT anime.
Image 3 is ONLY a costume / character identity reference for this class (same face, hair, costume, colours, weapon); do NOT copy its grid, layout, poses or background - the grid, body, poses and proportions come ONLY from Image 1.
Background: flat solid pure chroma green #00FF00 in every cell, completely empty, no gradient, no scenery, no ground shadow, no cast shadow. Each character fully inside its own cell, no overlapping between cells."""


def raw_call(method, params=None, timeout=90):
    CNT[0] += 1
    p = {"jsonrpc": "2.0", "id": CNT[0], "method": method, "params": params or {}}
    req = urllib.request.Request("http://127.0.0.1:47821/mcp", data=json.dumps(p).encode(),
        headers={"Content-Type": "application/json", "Accept": "application/json, text/event-stream",
                 "Authorization": "Bearer " + TOKEN}, method="POST")
    body = urllib.request.urlopen(req, timeout=timeout).read().decode("utf-8", "ignore")
    if body.lstrip().startswith("event:") or "\ndata:" in body[:100]:
        body = [l[5:].strip() for l in body.splitlines() if l.startswith("data:")][-1]
    return json.loads(body)


def tool(name, args, retries=8, pause=2.0):
    last = None
    for i in range(retries):
        try:
            r = raw_call("tools/call", {"name": name, "arguments": args})
            res = r.get("result", {})
            if res.get("isError"):
                print("TOOLERR", name, json.dumps(res, ensure_ascii=False)[:400], flush=True)
            return res
        except Exception as e:
            last = e; print("retry", name, i, type(e).__name__, str(e)[:80], flush=True); time.sleep(pause)
    raise last


def upload(path, name):
    p = pathlib.Path(path); data = p.read_bytes()
    ctype = "image/jpeg" if data[:3] == b"\xff\xd8\xff" else "image/png"
    fname = name + (".jpg" if ctype == "image/jpeg" else ".png")
    r = tool("create_upload", {"filename": fname, "content_type": ctype, "size_bytes": len(data)})
    sc = r.get("structuredContent") or {}
    if not sc.get("upload_url"):
        raise RuntimeError("no upload_url: " + str(r)[:300])
    for i in range(6):
        try:
            req = urllib.request.Request(sc["upload_url"], data=data, headers={"Content-Type": ctype}, method="PUT")
            urllib.request.urlopen(req, timeout=120).read()
            return sc["asset_id"]
        except Exception as e:
            print("PUT retry", i, type(e).__name__, str(e)[:80], flush=True); time.sleep(2)
    raise RuntimeError("upload put failed")


def load_state():
    return json.loads(STATE.read_text(encoding="utf-8")) if STATE.exists() else {}


def save_state(st):
    STATE.write_text(json.dumps(st, ensure_ascii=False, indent=2), encoding="utf-8")


def ensure_assets(st):
    assets = st.setdefault("_assets", {})
    for sex in ("male", "female"):
        k = f"template_{sex}"
        if k not in assets:
            assets[k] = upload(ROOT / "templates" / f"base_{sex}_repaint_8x6.png", k)
            print("UPLOAD", k, assets[k], flush=True); save_state(st)
    for cls in CLASSES:
        k = f"ref_{cls}"
        if k not in assets:
            assets[k] = upload(pathlib.Path(r"D:\BuildTools\merc-art-2001-assets\seed") / f"{cls}_idle.png", k)
            print("UPLOAD", k, assets[k], flush=True); save_state(st)
    return assets


def submit(classes):
    st = load_state(); assets = ensure_assets(st)
    for cls in classes:
        if cls in st and st[cls].get("task_id") and not st[cls].get("failed"):
            print("SKIP", cls, st[cls].get("status")); continue
        prompt = COMMON.format(desc=DESCS[cls])
        params = {"metadata.resolution": "1k", "size": "1:1"}
        inputs = [
            {"asset_id": assets[f"template_{SEX[cls]}"], "kind": "image", "role": "reference"},
            {"asset_id": REF2001, "kind": "image", "role": "reference"},
            {"asset_id": assets[f"ref_{cls}"], "kind": "image", "role": "reference"},
        ]
        try:
            est = tool("estimate_cost", {"model": MODEL, "prompt": prompt, "params": params, "inputs": inputs, "count": 1}).get("structuredContent", {})
            print("EST", cls, json.dumps(est.get("cost", est), ensure_ascii=False)[:200], flush=True)
            gs = tool("generate_image", {"model": MODEL, "prompt": prompt, "params": params, "inputs": inputs, "count": 1,
                                         "idempotency_key": f"merctpl-{cls}-{uuid.uuid4().hex}"}).get("structuredContent", {})
            st[cls] = {"task_id": gs.get("task_id", ""), "status": gs.get("status", "submitted"), "prompt": prompt,
                       "params": params, "inputs": inputs, "created": int(time.time())}
            save_state(st)
            print("SUBMIT", cls, st[cls]["task_id"], st[cls]["status"], flush=True)
        except Exception as e:
            print("SUBMIT-ERR", cls, type(e).__name__, str(e)[:160], flush=True)
        time.sleep(0.5)


def download(url, dest):
    for attempt in range(4):
        r = subprocess.run(["curl.exe", "-L", "--ssl-no-revoke", "--fail", "--silent", "--show-error", url, "-o", str(dest)], capture_output=True)
        if r.returncode == 0 and dest.exists() and dest.stat().st_size > 10000:
            return dest.stat().st_size
        print("curl retry", attempt, r.returncode, r.stderr.decode("utf-8", "ignore")[:100], flush=True); time.sleep(2)
    return 0


def poll(wait_s=300):
    st = load_state(); t0 = time.time()
    while True:
        pending = [k for k in CLASSES if k in st and not st[k].get("done") and st[k].get("task_id")]
        if not pending:
            print("ALL DONE", flush=True); return
        for k in pending:
            v = st[k]
            try:
                sc = tool("get_task", {"task_id": v["task_id"], "wait_seconds": 15}, retries=5, pause=1.5).get("structuredContent", {})
                status = sc.get("status") or sc.get("state") or "unknown"; v["status"] = status
                if status in ("succeeded", "completed", "success"):
                    outs = sc.get("outputs") or []
                    url = (outs[0].get("url", "") if outs else "") or sc.get("url", "")
                    if url:
                        dest = SEED / f"{k}_once.png"; n = download(url, dest)
                        if n:
                            v.update({"done": True, "file": str(dest), "url": url, "sha256": hashlib.sha256(dest.read_bytes()).hexdigest(),
                                      "cost": sc.get("cost") or sc.get("settlement") or {}})
                            print("DONE", k, dest, n, flush=True)
                        else:
                            print("DL-FAIL", k, url, flush=True)
                    else:
                        print("NO-URL", k, json.dumps(sc, ensure_ascii=False)[:300], flush=True)
                elif status in ("failed", "error", "cancelled"):
                    v["failed"] = True; v["done"] = True; print("FAILED", k, json.dumps(sc, ensure_ascii=False)[:300], flush=True)
                else:
                    print("POLL", k, status, flush=True)
            except Exception as e:
                print("POLL-ERR", k, type(e).__name__, str(e)[:100], flush=True)
            save_state(st)
        if all(v.get("done") for k, v in st.items() if k in CLASSES and v.get("task_id")):
            print("ALL DONE", flush=True); return
        if time.time() - t0 > wait_s:
            print("WAIT-LIMIT, pending:", [k for k in CLASSES if k in st and not st[k].get("done")]); return
        time.sleep(1.5)


def status():
    st = load_state()
    for k in CLASSES:
        v = st.get(k, {})
        print(k, v.get("status"), "done" if v.get("done") else "pending", v.get("task_id", ""))


if __name__ == "__main__":
    cmd = sys.argv[1] if len(sys.argv) > 1 else "status"
    if cmd == "submit":
        submit(sys.argv[2:] or CLASSES)
    elif cmd == "poll":
        poll(int(sys.argv[sys.argv.index("--wait") + 1]) if "--wait" in sys.argv else 300)
    elif cmd == "status":
        status()
    elif cmd == "upload":
        st = load_state(); ensure_assets(st); save_state(st)
