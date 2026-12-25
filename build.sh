#!/bin/sh
# builds hmbtn.exe with MSYS2's 64-bit gcc; extra arguments go to make
cd "$(dirname "$0")" && PATH="/c/msys64/mingw64/bin:/c/msys64/usr/bin:$PATH" make -j12 "$@"
