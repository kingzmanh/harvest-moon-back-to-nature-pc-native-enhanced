#!/bin/sh
# widetest.sh <folder> <aspect> <input after the save is loaded> [seconds] [interval] [from]: hidden run from the save beside the tree
cd "$(dirname "$0")/.."; R=build/$1; mkdir -p $R/memcards; cp build/tree_save.mcd $R/memcards/card1.mcd
for try in 1 2 3 4 5; do        # on a busy computer the presses can miss the menus
HMBTN_PACKETLOG=1 HMBTN_ASPECT=$2 RUN=$R SCALE=${SCALE-2} HMBTN_SHOTFROM=${6-1200} sh tools/runtest.sh ${5-100} ${4-10} "$(python tools/input.py 1000:start,1100:start 1300-1800/90:cross $3)"
grep -q "card: loaded.*32768" $R/hmbtn.log && break
done
