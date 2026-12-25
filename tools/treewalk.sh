#!/bin/sh
# treewalk.sh <tag> [scale]: three walks around the farm's tree at once -> build/run/tree_<tag>.png
cd "$(dirname "$0")/.."; X="5000-7400/60:cross"; T=$1; export SCALE=${2-4}
(FROM=7840 sh tools/farmtest.sh tw1 13 40 "$X,7500:down*330,7850:left*130") &
(FROM=7700 sh tools/farmtest.sh tw2 13 40 "$X,7500:down*200,7720:left*170,7900:down*150") &
(FROM=7700 sh tools/farmtest.sh tw3 13 40 "$X,7500:down*260,7780:left*200") & wait
grep -h "OpenGL:\|CRASH\|shader" build/tw?/hmbtn.log | head
python - $T <<'P'
import glob,sys
from PIL import Image
s=Image.new('RGB',(2000,1125))
for r,(k,a,b) in enumerate((('tw1',7850,8060),('tw2',7740,8100),('tw3',7780,8040))):
    f=[x for x in sorted(glob.glob('build/%s/shot_*.bmp'%k)) if a<int(x[-9:-4])<b]; f=[f[int(i*len(f)/4)] for i in range(4)] if f else []
    print(k,[x[-9:-4] for x in f])
    for i,x in enumerate(f): s.paste(Image.open(x).convert('RGB').resize((500,375)),(i*500,r*375))
s.save('build/run/tree_%s.png'%sys.argv[1])
P
