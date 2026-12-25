#!/bin/sh
# windtest.sh <tag>: stands beside the farm's tree in a clear day's wind, a storm's and none -> build/run/wind_<tag>.png
cd "$(dirname "$0")/.."; W="5000-7400/60:cross,7500:down*200,7720:left*110"
r() { d=$1; shift; (env "$@" HMBTN_RAM=8000 FROM=7900 sh tools/farmtest.sh $d ${SEC-13} 10 "$W" >/dev/null 2>&1); }
r wa HMBTN_WEATHER=0 & r wb HMBTN_WEATHER=3 & r wc HMBTN_WIND=0 & wait
grep -H "OpenGL:\|CRASH\|shader\|error" build/w[abc]/hmbtn.log | head
grep -h "on the card" build/w[abc]/hmbtn.log | tail -3
python - $1 <<'P'
import glob,sys
import numpy as np
from PIL import Image
s=Image.new('RGB',(2000,2400))
for r,k in enumerate('abc'):
    f=[x for x in sorted(glob.glob('build/w%s/shot_*.bmp'%k)) if 7900<=int(x[-9:-4])<8900]
    p=np.stack([np.asarray(Image.open(x).convert('L').resize((640,480)),np.float32) for x in f[:80]])
    d=np.abs(np.diff(p,axis=0)); print('wind',k,len(f),'pictures; change from one to the next: mean %.2f, by time'%d.mean(),[round(float(v),1) for v in d.mean((1,2))[::8]])
    for i in range(4): s.paste(Image.open(f[min(len(f)-1,10+i*9)]).convert('RGB').resize((500,375)),(i*500,r*375))
    from PIL import ImageFilter
    m=p.mean(0)
    for i in range(5):       # the gusts alone: what is brighter or darker than usual, blurred
        g=Image.fromarray(np.clip(128+(p[10+i*4]-m)*8,0,255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(9)); s.paste(g.resize((400,300)),(i*400,1500+r*300))
    h=np.clip(p.std(0)*5,0,255).astype(np.uint8); s.paste(Image.fromarray(h).resize((500,375)),(r*500,1125))
s.save('build/run/wind_%s.png'%sys.argv[1])
P
