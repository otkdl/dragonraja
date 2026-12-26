import struct, os, glob
base = r'D:\DragonRajaGM\gm-client\Char'
def parse(spr):
    p = os.path.join(base, f'{spr:03d}AniTable.bin')
    if not os.path.exists(p): return None
    with open(p,'rb') as f:
        f.seek(21)
        tabs=[]
        for i in range(24):
            raw=f.read(404)
            if len(raw)<404: break
            n=struct.unpack_from('<i',raw,0)[0]
            dx=raw[4+40:4+80]
            tabs.append((n,list(dx)))
    out={}
    for idx in (1,12):
        n,dx=tabs[idx]
        d=sum(dx[:n]) if n>0 else 0
        delay = int(1000*(32.0*n/d)/15.0) if d else 0
        out[idx]=(n,d,delay)
    return out
for spr in (0,1,81,83,84,85):
    print(spr, parse(spr))
