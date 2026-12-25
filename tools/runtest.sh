#!/bin/sh
# hidden, muted test run: runtest.sh <vertical blanks between shots> <seconds> [input script]
# pictures and log land in build/run
cd "$(dirname "$0")/.." && H="$PWD" && R=${RUN-build/run}; mkdir -p "$R" && cp SDL2.dll "$R"/ && cd "$R" && rm -f shot_*.bmp hmbtn.log
export HMBTN_HIDDEN=${HIDDEN-1} HMBTN_TURBO=${TURBO-1} HMBTN_SHOTS=$1 HMBTN_INPUT="$3" HMBTN_SCALE=${SCALE-1}
export HMBTN_DISC="$H/disc/Harvest Moon - Back to Nature (USA).bin"
[ -z "$HMBTN_TURBO" ] && unset HMBTN_TURBO
[ -z "$HMBTN_INPUT" ] && unset HMBTN_INPUT
timeout $2 "$H"/${EXE-hmbtn.exe}
echo "exit $?"
