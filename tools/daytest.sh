#!/bin/sh
# daytest.sh <picture> <farm map 0-23> <walk> <first shot> <minutes of the day...>: the same place at several times, hidden, side by side
cd "$(dirname "$0")/.."; O=$1; M=$2; IN=$3; F=$4; shift 4
for t in "$@"; do (HMBTN_FARMMAP=$M HMBTN_TIME=$t SCALE=${SCALE-4} sh tools/widetest.sh day_$t 16:9 "$IN" 5 100 $F >/dev/null)& done; wait
python - "$O" "$@" <<'P'
import sys,glob
from PIL import Image
T=sys.argv[2:]; S=Image.new('RGB',(1740,492*((len(T)+1)//2)))
for k,t in enumerate(T):
    f=sorted(glob.glob(f'build/day_{t}/shot_*.bmp'))
    if f: S.paste(Image.open(f[0]).convert('RGB').resize((866,488)),(k%2*870,k//2*492))
S.save(sys.argv[1])
P
grep -hE "OpenGL:|crash|exception" build/day_*/hmbtn.log | sort | uniq -c
