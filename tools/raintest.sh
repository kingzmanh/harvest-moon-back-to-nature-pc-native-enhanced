#!/bin/sh
# raintest.sh: hidden runs in rain and storm at four places on the farm -> build/rain.png
cd "$(dirname "$0")/.."; export SCALE=${SCALE-4}
(HMBTN_GRASSLOG=1 HMBTN_WEATHER=1 sh tools/widetest.sh g1 16:9 2300:down*150 4 7 2380 >/dev/null)&
(HMBTN_GRASSLOG=1 HMBTN_WEATHER=3 sh tools/widetest.sh g2 16:9 2300:down*150 4 7 2380 >/dev/null)&
(HMBTN_WEATHER=1 sh tools/widetest.sh g3 16:9 2300:left*70+down*200 4 7 2520 >/dev/null)&
(HMBTN_WEATHER=1 sh tools/widetest.sh g4 16:9 2300:down*150,2460:right*200,2670:up*200 5 7 2880 >/dev/null)& wait
grep -h "OpenGL:\|shader\|link\|CRASH" build/g?/hmbtn.log | head -20; grep -h "on the card" build/g1/hmbtn.log build/g2/hmbtn.log | tail -2
python - <<'P'
from PIL import Image
import glob
S=Image.new('RGB',(1714,966))
for r in range(4):
    f=sorted(glob.glob(f'build/g{r+1}/shot_*.bmp'))
    if f: S.paste(Image.open(f[min(6,len(f)-1)]).convert('RGB').resize((855,481)),(r%2*859,r//2*485))
S.save('build/rain.png')
P
