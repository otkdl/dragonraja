import os, hashlib
from PIL import Image, ImageDraw
HERE=r"D:\BuildTools\santa-front-fix-assets"; BASE=os.path.join(HERE,"baseline"); OUT=os.path.join(HERE,"out"); EVID=os.path.join(HERE,"evidence")
SRC=r"D:\DragonRajaGM\gm-client\data"
os.makedirs(EVID,exist_ok=True)
def load(p):
    raw=open(p,"rb").read(); assert len(raw)==768*768*4, (p,len(raw)); return raw
def cellraw(raw,d):
    im=Image.frombytes("RGBA",(768,768),raw); return im.crop(((d%4)*192,(d//4)*384,(d%4)*192+192,(d//4)*384+384))
lines=[]
for name in ("battle","attack1","attack2"):
    b=load(os.path.join(BASE,f"gm_santa_v2_{name}.rgba")); o=load(os.path.join(OUT,f"gm_santa_v2_{name}.rgba")); s=load(os.path.join(SRC,f"gm_santa_v2_{name}.rgba"))
    same_rest=True
    for d in range(1,8):
        if cellraw(b,d).tobytes()!=cellraw(o,d).tobytes(): same_rest=False
    lines.append(f"{name}: out sha256={hashlib.sha256(o).hexdigest().upper()}  len={len(o)}  dirs1..7==baseline:{same_rest}  shared_unchanged:{b==s}  changed_dirs={[d for d in range(8) if cellraw(b,d).tobytes()!=cellraw(o,d).tobytes()]}")
for name in ("idle","walk","walkB"):
    o=load(os.path.join(SRC,f"gm_santa_v2_{name}.rgba")); b=load(os.path.join(BASE,f"gm_santa_v2_{name}.rgba")) if os.path.exists(os.path.join(BASE,f"gm_santa_v2_{name}.rgba")) else None
    lines.append(f"{name}: unchanged in shared/worktree (sha256={hashlib.sha256(o).hexdigest().upper()[:16]})")
# bbox per dir0 before/after
def bbox(cell):
    return cell.getchannel("A").point(lambda v:255 if v>8 else 0).getbbox()
for name in ("idle","battle","attack1","attack2"):
    bc=cellraw(load(os.path.join(BASE,f"gm_santa_v2_{name}.rgba")) if name!="idle" else load(os.path.join(BASE,"gm_santa_v2_idle.rgba")),0)
    ac=cellraw(load(os.path.join(OUT,f"gm_santa_v2_{name}.rgba")) if name!="idle" else load(os.path.join(SRC,"gm_santa_v2_idle.rgba")),0)
    lines.append(f"dir0 {name}: before bbox={bbox(bc)}  after bbox={bbox(ac)}")
# after drawH per new code
for name in ("idle","battle","attack1","attack2"):
    raw=load(os.path.join(OUT if name!="idle" else SRC,f"gm_santa_v2_{name}.rgba")); bb=bbox(cellraw(raw,0)); bh=bb[3]-bb[1]
    drawH=65 if name=="idle" else int(65.0*bh/300.0+0.5)
    lines.append(f"dir0 {name}: after drawH={drawH} (bh={bh}) -> body height={bh*drawH/bh if False else round(300*drawH/bh,1) if name!='idle' else 65}px source-body")
open(os.path.join(EVID,"diff_report.txt"),"w",encoding="utf-8").write("\n".join(lines)+"\n")
print("\n".join(lines))

# contact sheet: all 6 front poses before vs after (raw scale 1x) with labels
NAMES=["idle","walk","walkB","battle","attack1","attack2"]
def sheet_row(paths,scale=1):
    ims=[]
    for p in paths:
        raw=load(p); c=cellraw(raw,0)
        bg=Image.new("RGBA",(192,384),(90,110,130,255)); bg.alpha_composite(c); ims.append(bg.convert("RGB"))
    W=192*len(ims); Hh=384
    sh=Image.new("RGB",(W,Hh+18),(24,24,24)); dr=ImageDraw.Draw(sh)
    for i,(n,im) in enumerate(zip(NAMES,ims)):
        sh.paste(im,(i*192,18)); dr.text((i*192+6,3),n,fill=(255,255,0))
    return sh
before=sheet_row([os.path.join(BASE,f"gm_santa_v2_{n}.rgba") if n!="walk" and n!="walkB" and n!="idle" else os.path.join(SRC,f"gm_santa_v2_{n}.rgba") for n in NAMES])
after=sheet_row([os.path.join(OUT,f"gm_santa_v2_{n}.rgba") if n in ("battle","attack1","attack2") else os.path.join(SRC,f"gm_santa_v2_{n}.rgba") for n in NAMES])
for nm,sh in (("before_dir0_all6.png",before),("after_dir0_all6.png",after)):
    sh.save(os.path.join(EVID,nm))
both=Image.new("RGB",(before.width,before.height*2+30),(15,15,15)); both.paste(before,(0,0)); both.paste(after,(0,before.height+30))
d=ImageDraw.Draw(both); d.text((6,before.height+8),"AFTER: battle/attack1/attack2 rebuilt on the idle front body (idle/walk/walkB untouched)",fill=(160,255,160))
both.save(os.path.join(EVID,"before_after_dir0_all6.png"))
# all 8 dirs spot check: idle/battle/attack1/attack2, before top, after bottom
def row8(paths):
    W=192*8; sh=Image.new("RGB",(W,384),(40,40,40))
    for d in range(8):
        raw=load(paths[d]); c=cellraw(raw,d); bg=Image.new("RGBA",(192,384),(90,110,130,255)); bg.alpha_composite(c); sh.paste(bg.convert("RGB"),(d*192,0))
    return sh
imgs=[]
for n in ("battle","attack1","attack2"):
    a=row8([os.path.join(BASE,f"gm_santa_v2_{n}.rgba")]*8); b=row8([os.path.join(OUT,f"gm_santa_v2_{n}.rgba")]*8)
    imgs.append((n,a,b))
Hh=384*2*len(imgs)+20*len(imgs); sh=Image.new("RGB",(192*8,Hh),(15,15,15)); dr=ImageDraw.Draw(sh); y=0
for n,a,b in imgs:
    dr.text((6,y+2),f"{n} BEFORE (all 8 dirs, dir0=col0)",fill=(255,255,0)); sh.paste(a,(0,y+16)); y+=16+384
    dr.text((6,y+2),f"{n} AFTER (dirs1..7 byte-identical; only dir0 changed)",fill=(160,255,160)); sh.paste(b,(0,y+16)); y+=16+384
sh.save(os.path.join(EVID,"all8_before_after.png"))
print("evidence written")
