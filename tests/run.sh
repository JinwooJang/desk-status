#!/bin/sh
# 사용법: LIBS=<LovyanGFX와 ArduinoJson이 있는 폴더> tests/run.sh [그림을 둘 폴더]
set -e
cd "$(dirname "$0")/.."
: "${LIBS:=$HOME/Arduino/libraries}"
B=build/host; O="${1:-build/preview}"; mkdir -p $B "$O"
L="$LIBS/LovyanGFX/src"
if [ ! -f $B/lgfx.a ]; then
  i=0
  for f in "$L"/lgfx/v1/*.cpp "$L"/lgfx/v1/misc/*.cpp "$L"/lgfx/v1/panel/Panel_Device.cpp "$L"/lgfx/v1/panel/Panel_FrameBufferBase.cpp "$L"/lgfx/v1/platforms/framebuffer/*.cpp "$L"/lgfx/Fonts/efont/*.c "$L"/lgfx/Fonts/IPA/*.c "$L"/lgfx/utility/*.c; do
    [ -f "$f" ] || continue
    i=$((i+1)); case $f in *.c) gcc -O1 -w -DLGFX_LINUX_FB -I"$L" -c "$f" -o $B/$i.o;; *) g++ -std=c++17 -O1 -w -DLGFX_LINUX_FB -I"$L" -c "$f" -o $B/$i.o;; esac
  done
  ar rcs $B/lgfx.a $B/[0-9]*.o
fi
gcc -c firmware/desk_status/fonts_data.c -o $B/fonts.o
for t in preview toys; do
  g++ -std=c++17 -O1 -Wall -Wextra -DLGFX_LINUX_FB -isystem "$L" -isystem "$LIBS/ArduinoJson/src" tests/$t.cpp $B/fonts.o $B/lgfx.a -lpthread -o $B/$t
  $B/$t "$O"
done
