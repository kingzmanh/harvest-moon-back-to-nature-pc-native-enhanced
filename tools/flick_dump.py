# every map's surfaces and pictures for flickscan: flick_dump.py <folder> [maps...]
import sys,os,struct,hashlib,numpy as np
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import allmaps as am, mapmodel as mm
out=sys.argv[1]; os.makedirs(out,exist_ok=True); N=len(am.T)//4
for n in map(int,sys.argv[2:] or range(N)):
    try: h,(nobj,polys,odd,clip)=am.load(n)
    except Exception as e: continue
    if not polys: continue
    model=0x80000100; cen=mm.W(model+4)
    open(f'{out}/m{n:03d}.cen','wb').write(b''.join(struct.pack('<3h',*[mm.S(cen+4+8*o+2*i) for i in range(3)]) for o in range(nobj)))
    b=bytearray(struct.pack('<4sii',b'FLK1',n,len(polys)))
    for q in polys:
        k=len(q['v']); v=[c for p in q['v'] for c in p]+[0]*(3*(4-k)); uv=[c for p in q.get('uv',[(0,0)]*k) for c in p]+[0]*(2*(4-k)); c=q['c']; c=[c[i] if i<k else (0,0,0) for i in range(4)]
        b+=struct.pack('<5i12h8B12B',k|(16 if 'uv' in q else 0)|(32 if q['mode']&2 else 0),q['flags'],q.get('tpage',0),q.get('clut',0),q['obj'],*v,*uv,*[x for t in c for x in t])
    open(f'{out}/m{n:03d}.flk','wb').write(bytes(b)+mm.vram.astype('<u2').tobytes())
