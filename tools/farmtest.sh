#!/bin/sh
# farmtest.sh <folder> [seconds] [shot interval] [input after leaving the house]: the day-3 save, out on the farm
cd "$(dirname "$0")/.." ; R=build/$1; mkdir -p $R/memcards; [ -f $R/memcards/card1.mcd ] || cp build/save2/memcards/card1.mcd $R/memcards/
RUN=$R SCALE=${SCALE-4} HMBTN_GRASSLOG=1 HMBTN_SHOTFROM=${FROM-2300} sh tools/runtest.sh ${3-200} ${2-8} "$(python tools/input.py 1000:start,1100:start 1300-1800/90:cross '2000:right*100,2150:down*200,2360:up*20,2400:right*30,2440:down*200' 2700-5000/60:cross ${4})"
