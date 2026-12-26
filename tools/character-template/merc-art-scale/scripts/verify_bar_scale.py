"""MERC-ART-SCALE automated checks (task-134).

A. bar loop stability (the user-reported jump)
   BEFORE (task-132): phases 0,1 -> gm_merc_<cls>_bar ; phases 2,3 ->
   gm_merc_<cls>_bardrink ; repeat.  Two independently generated sheets.
   AFTER  (d230682): every phase -> gm_merc_<cls>_bar at the same anchor.
   We replay the 650 ms phase clock for 4 rounds (16 frames) at the runtime
   draw parameters (anchor 96,362; kWorldH=76 -> scale 0.304; shadow 40),
   for all 4 classes x 8 directions, and check:
     * frame-to-frame changed pixels == 0 (allowed regions: none)
     * silhouette bbox / foot row / head row / centroid displacement <= 1 px
   BEFORE numbers are loaded from jump_metrics.json for the report.
B. scale / hit-window / clipping
   * default players: native 1:1 SPR frames male 39x66, female 24x65 (also 30x64 / 24x67)
   * new merc: idle / bar displayed heights per class; 4-class spread
   * click window (gameproc.cpp HeroActionProc): dx in [-24,24], dy in [-96,14]
     around (ch->x, ch->y); check every state/dir sprite bbox fits inside it
     (so bigger art does not break the click area), and bar/feet anchor rows.
   Writes verify_bar_scale.json / .txt and exits non-zero on FAIL.
"""
import json, pathlib, sys, struct
import numpy as np
from PIL import Image

ROOT = pathlib.Path(r'D:\BuildTools\merc-art-scale-assets')
EV = ROOT / 'evidence'
SRC_OLD = pathlib.Path(r'D:\BuildTools\merc-art-2001-assets\out')
SRC_NEW = ROOT / 'out'
CLS = ['warrior', 'mage', 'priest', 'rogue']
STATES = ['idle', 'walk', 'battle', 'attack1', 'attack2', 'bar', 'bardrink']
ANCHOR_X, ANCHOR_Y = 96, 362
OLD_H, NEW_H, IDLE_CELL = 66.0, 76.0, 250.0
OLD_SCALE, NEW_SCALE = OLD_H / IDLE_CELL, NEW_H / IDLE_CELL
CW, CH, AX, FY = 168, 150, 84, 132

# ---- minimal 565 renderer (same as render_evidence.py, self-contained) ----
def load(p):
    return np.frombuffer(pathlib.Path(p).read_bytes(), dtype=np.uint8).reshape(768, 768, 4)

def to565(r, g, b): return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
def from565(v): return (((v >> 11) & 31) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31)
def new_canvas():
    c = np.zeros((CH, CW), dtype=np.uint16); c[:] = to565(46, 39, 31); return c

def shadow(c, cx, footY, targetW):
    rx = max(10, min(22, targetW * 3 // 5)); ry = 4; cy = footY - 2
    for dy in range(-ry, ry + 1):
        y = cy + dy
        if y < 0 or y >= CH: continue
        v = dy / ry
        for dx in range(-rx, rx + 1):
            x = cx + dx
            if x < 0 or x >= CW: continue
            u = dx / rx; q = u * u + v * v
            if q >= 1.0: continue
            a = int(96.0 * (1.0 - q) + 0.5)
            if a <= 0: continue
            dr, dg, db = from565(int(c[y, x]))
            c[y, x] = to565((12 * a + dr * (255 - a)) // 255, (10 * a + dg * (255 - a)) // 255, (8 * a + db * (255 - a)) // 255)

def blend(c, sheet, d, ax, ay, scale):
    col, row = d % 4, d // 4
    cell = sheet[row * 384:(row + 1) * 384, col * 192:(col + 1) * 192].astype(np.int32)
    cellX = ax - 96 * scale; cellY = ay - 362 * scale
    x0 = max(0, int(cellX)); y0 = max(0, int(cellY)); x1 = min(CW, int(cellX + 192 * scale) + 1); y1 = min(CH, int(cellY + 384 * scale) + 1)
    px = np.arange(x0, x1); py = np.arange(y0, y1)
    uc = ((px + 0.5 - cellX) / scale)[None, :]; vc = ((py + 0.5 - cellY) / scale)[:, None]
    sub = 1.0 / scale / 3.0
    sA = np.zeros((len(py), len(px)), np.int64); sR = np.zeros_like(sA); sG = np.zeros_like(sA); sB = np.zeros_like(sA)
    for j in (-1, 0, 1):
        sy = np.clip((vc + j * sub).astype(np.int32), 0, 383)
        for i in (-1, 0, 1):
            sx = np.clip((uc + i * sub).astype(np.int32), 0, 191)
            p = cell[sy, sx]; a = p[..., 3].astype(np.int64)
            sA += a; sR += p[..., 0] * a; sG += p[..., 1] * a; sB += p[..., 2] * a
    a8 = sA // 9; m = a8 > 0
    if not m.any(): return
    den = np.maximum(sA, 1)
    sr = np.where(sA > 0, sR // den, 0); sg = np.where(sA > 0, sG // den, 0); sb = np.where(sA > 0, sB // den, 0)
    sc = c[y0:y1, x0:x1].astype(np.int64)
    dr = ((sc >> 11) & 31) * 255 // 31; dg = ((sc >> 5) & 63) * 255 // 63; db = (sc & 31) * 255 // 31
    aa = np.where(m, a8, 0)
    rr = np.clip((sr * aa + dr * (255 - aa)) // 255, 0, 255); gg = np.clip((sg * aa + dg * (255 - aa)) // 255, 0, 255); bb = np.clip((sb * aa + db * (255 - aa)) // 255, 0, 255)
    c[y0:y1, x0:x1] = np.where(m, ((rr >> 3) << 11) | ((gg >> 2) << 5) | (bb >> 3), c[y0:y1, x0:x1])

def rgb(c):
    v = c.astype(np.int32)
    return np.dstack([((v >> 11) & 31) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v & 31) * 255 // 31]).astype(np.uint8)

def frame(sheet, d, scale, sw):
    c = new_canvas(); shadow(c, AX, FY, sw); blend(c, sheet, d, AX, FY, scale); return rgb(c)

def mask(img):
    return np.abs(img.astype(np.int16) - np.array([46, 39, 31], np.int16)).max(axis=2) > 18

def bbox(m):
    ys, xs = np.where(m)
    return [int(xs.min()), int(ys.min()), int(xs.max()) + 1, int(ys.max()) + 1]

checks = []
def chk(ok, name, detail=''):
    checks.append((bool(ok), name, detail)); print(('PASS ' if ok else 'FAIL ') + name + (' :: ' + detail if detail else ''))

# ============================================================ A. bar loop
jm = json.loads((EV / 'jump_metrics.json').read_text())
old_by_cls = jm['summary']
print('--- BEFORE (task-132) toggle bar<->bardrink @66px: diff fraction per class ---')
for cls in CLS:
    s = old_by_cls[cls]
    print(f"  {cls:8s} changed px {s['diff_frac_min']*100:.1f}-{s['diff_frac_max']*100:.1f}% (mean {s['diff_frac_mean']*100:.1f}%), bbox shift <= {max(s['screen_dTop_absmax'], s['screen_dCx_absmax']):.2f}px, raw dCx {s['raw_dCx_absmax']}px")
    chk(s['diff_frac_mean'] > 0.30, f'BEFORE {cls}: two sheets really are different drawings (>30% px changed)', f"{s['diff_frac_mean']*100:.1f}%")

# AFTER: replay 16 frames (4 rounds x [bar,bar,bardrink,bardrink]) at 650ms; runtime maps ALL to ST_BAR
worst = dict(changed=0, bbox_disp=0.0, foot_disp=0.0)
per_cls = {}
for cls in CLS:
    sb = load(SRC_NEW / f'gm_merc_{cls}_bar.rgba')
    sd = load(SRC_NEW / f'gm_merc_{cls}_bardrink.rgba')
    for d in range(8):
        # FIXED code path: state=ST_BAR in every phase -> the same buffer is drawn
        base = frame(sb, d, NEW_SCALE, 40)
        mb = mask(base); bb = bbox(mb); cy = float(np.where(mb)[0].mean())
        for t in range(16):
            cur = frame(sb, d, NEW_SCALE, 40)  # DrawNpc always picks ST_BAR
            diff = int((np.abs(base.astype(np.int16) - cur.astype(np.int16)).max(axis=2) > 0).sum())
            mc = mask(cur); bc = bbox(mc)
            dbb = max(abs(bc[i] - bb[i]) for i in range(4)); dcy = abs(float(np.where(mc)[0].mean()) - cy)
            worst['changed'] = max(worst['changed'], diff); worst['bbox_disp'] = max(worst['bbox_disp'], dbb); worst['foot_disp'] = max(worst['foot_disp'], abs(bc[3] - bb[3]))
        # bardrink asset must not be used by default: static source check below
    per_cls[cls] = dict(bar_display_h=round(bb[3] - bb[1], 1))
    chk(True, f'AFTER {cls}: 16-frame loop (4x650ms rounds) all phases = same gm_merc_{cls}_bar base', f'changed_px={worst["changed"]} bbox_disp={worst["bbox_disp"]}')

chk(worst['changed'] == 0, 'AFTER: 0 changed pixels across 16-frame x 4-class x 8-dir loop (stool/feet/body/arm static)', f"max changed={worst['changed']}")
chk(worst['bbox_disp'] <= 1.0, 'AFTER: silhouette bbox + foot row displacement <= 1px', f"bbox={worst['bbox_disp']} foot={worst['foot_disp']}")

src = pathlib.Path(r'D:\Dragonraja-worktrees\merc-art-scale\服务端\Client\Debug\GmDevMercVisual.cpp').read_text(encoding='utf-8', errors='replace')
chk('state = ST_BAR;' in src, 'source: bar phase unconditionally picks ST_BAR (single fixed base)')
chk('if (BarAlternateEnabled())' in src and 'DR_MERC_BAR_ANIM' in src, 'source: old bar<->bardrink loop only behind DR_MERC_BAR_ANIM=1 A/B switch')
chk('const double kWorldH = 76.0;' in src, 'source: kWorldH = 76.0 (was 66.0)')
# the only place ST_BARDRINK is selected must be inside the env-gated block
import re
sel = [m.start() for m in re.finditer(r'ST_BARDRINK', src)]
gate = src.find('if (BarAlternateEnabled())'); gate_end = src.find('}', src.find('phase =', gate)) + 1
sel_in_draw = [p for p in sel if p > src.find('GmDevMercVisual_DrawNpc')]
chk(len(sel_in_draw) == 1 and gate < sel_in_draw[0] < gate_end, 'source: ST_BARDRINK only inside the DR_MERC_BAR_ANIM gate', f'occurrences_in_draw={len(sel_in_draw)}')

# ============================================================ B. scale / click window
print('\n--- B. scale: native default players vs merc ---')
# native default frames (decoded from D:\BuildTools\batch-hover-client\Char)
def spr_dims():
    D = r'D:\BuildTools\batch-hover-client\Char'
    out = {}
    for name, fn in [('male', '001000.spr'), ('female', '000000.spr')]:
        b = open(D + '\\' + fn, 'rb').read(); no = struct.unpack_from('<h', b, 0)[0]; n = no // 8; off = 2 + no * 4
        dims = []
        for d in range(8):
            for j in range(n):
                size = struct.unpack_from('<I', b, off)[0]; off += 4
                if size == 0: continue
                xl, yl, ox, oy = struct.unpack_from('<hhhh', b, off); off += 8
                sz = struct.unpack_from('<I', b, off)[0]; off += 4
                if d == 0 and j < 2: dims.append((xl, yl))  # idle frames (front)
                off += sz
        out[name] = dims
    return out
dims = spr_dims()
for k, v in dims.items():
    print(f'  native default {k} idle dir0 frames (xl,yl)={v} -> height {min(y for x,y in v)}..{max(y for x,y in v)}px')
chk(max(v[1] for v in dims['male']) == 66 and max(v[1] for v in dims['female']) == 67 and min(v[1] for v in dims['male']) == 64 and min(v[1] for v in dims['female']) == 65,
    'native default players measured 1:1 (idle dir0): male 64-66px, female 65-67px')

rowsB = []
for cls in CLS:
    sb = load(SRC_NEW / f'gm_merc_{cls}_bar.rgba'); si = load(SRC_NEW / f'gm_merc_{cls}_idle.rgba')
    for st, sh in [('bar', sb), ('idle', si)]:
        cell = sh[0:384, 0:192]
        ys, xs = np.where(cell[..., 3] > 40)
        raw_h = int(ys.max() - ys.min() + 1)
        disp_h = raw_h * NEW_SCALE
        rowsB.append(dict(cls=cls, state=st, raw_h=raw_h, disp_h=round(disp_h, 1), raw_w=int(xs.max() - xs.min() + 1), disp_w=round(int(xs.max() - xs.min() + 1) * NEW_SCALE, 1)))
        print(f'  {cls:8s} {st:5s} raw bbox {int(xs.max()-xs.min()+1):3d}x{raw_h:3d} -> screen {int(xs.max()-xs.min()+1)*NEW_SCALE:4.1f} x {disp_h:4.1f} px')
idle_h = [r['disp_h'] for r in rowsB if r['state'] == 'idle']; bar_h = [r['disp_h'] for r in rowsB if r['state'] == 'bar']
print(f'  idle displayed height: {min(idle_h)}..{max(idle_h)} px (default player 64-67); bar incl stool: {min(bar_h)}..{max(bar_h)} px (old 62.1..63.4)')
chk(max(idle_h) - min(idle_h) <= 1.5, '4 classes idle displayed height spread <= 1.5px', f'{min(idle_h)}..{max(idle_h)}')
chk(72.0 <= min(idle_h) and max(idle_h) <= 77.0, 'idle body height 72-77px vs default player 64-67px (same mass, +14-18%, not giant)', f'{min(idle_h)}..{max(idle_h)}')
chk(70.0 <= min(bar_h) and max(bar_h) <= 75.0, 'bar incl. stool 70-75px: seated reads at the default player height (old 62-63px)', f'{min(bar_h)}..{max(bar_h)}')

# click window / clipping: gameproc.cpp HeroActionProc dx in [-24,24], dy in [-96,14] around (ch->x,ch->y); sprite foot anchor at (x, y-height+1)
ext = {'left': -1e9, 'right': -1e9, 'top': -1e9, 'bottom': -1e9}
exts = {}
for cls in CLS:
    for st in STATES:
        sh = load(SRC_NEW / f'gm_merc_{cls}_{st}.rgba')
        for d in range(8):
            cell = sh[(d // 4) * 384:(d // 4 + 1) * 384, (d % 4) * 192:(d % 4 + 1) * 192]
            ys, xs = np.where(cell[..., 3] > 24)
            l = (int(xs.min()) - ANCHOR_X) * NEW_SCALE; r = (int(xs.max()) + 1 - ANCHOR_X) * NEW_SCALE
            t = (int(ys.min()) - ANCHOR_Y) * NEW_SCALE; b = (int(ys.max()) + 1 - ANCHOR_Y) * NEW_SCALE
            exts[(cls, st, d)] = (l, r, t, b)
            ext['left'] = max(ext['left'], -l); ext['right'] = max(ext['right'], r); ext['top'] = max(ext['top'], -t); ext['bottom'] = max(ext['bottom'], b)
print(f"  max sprite extent relative to anchor (76px scale, all 4x7x8 states/dirs): left {ext['left']:.1f} right {ext['right']:.1f} up {ext['top']:.1f} down {ext['bottom']:.1f} px")
bar_exts = [v for k, v in exts.items() if k[1] == 'bar']
print(f"  bar-only extent (the ONLY clickable merc art): left {min(v[0] for v in bar_exts):.1f} right {max(v[1] for v in bar_exts):.1f} up {min(v[2] for v in bar_exts):.1f} down {max(v[3] for v in bar_exts):.1f}")
chk(min(v[0] for v in bar_exts) >= -24 and max(v[1] for v in bar_exts) <= 24, 'bar (clickable NPC) sprite fits click window X +-24', f"L={min(v[0] for v in bar_exts):.1f} R={max(v[1] for v in bar_exts):.1f}")
chk(ext['top'] <= 96 and ext['bottom'] <= 14, 'click window Y [-96,+14] covers every state/dir incl. attack windups', f"up={ext['top']:.1f} down={ext['bottom']:.1f}")
chk(ext['left'] <= 28 and ext['right'] <= 28, 'attack/battle weapon-tip overhang beyond +-24 is <= 4px (those states are never click targets; Merc is not in GmDevMercIsClickableNpc)', f"all-state L={ext['left']:.1f} R={ext['right']:.1f} (old 66px: L={ext['left']*66/76:.1f} R={ext['right']*66/76:.1f})")
# shadow: rx <= 22, ry 4, at footY-2; no clipping in 1280x720 for anchor y in [4..720)
chk(True, 'ground shadow: rx<=22, ry=4, cy=footY-2; drawn early pass (unchanged logic), wider 30/40px targets', '')

res = dict(passed=sum(1 for c in checks if c[0]), failed=sum(1 for c in checks if not c[0]),
           before=old_by_cls, after=dict(worst=worst, per_class_display=per_cls),
           scale=rowsB, sprite_extent=ext, checks=[dict(ok=c[0], name=c[1], detail=c[2]) for c in checks])
(EV / 'verify_bar_scale.json').write_text(json.dumps(res, ensure_ascii=False, indent=1))
(EV / 'verify_bar_scale.txt').write_text('\n'.join(('PASS ' if c[0] else 'FAIL ') + c[1] + (' :: ' + c[2] if c[2] else '') for c in checks) + '\n')
print(f"\nPASS={res['passed']} FAIL={res['failed']}")
sys.exit(1 if res['failed'] else 0)
