#!/bin/bash
# Prova do glshim: compila o ogles_demo_02 do SDK (fontes) como DLL i686 usando glshim/zglw.c no lugar de
# EGL_1x.c/GLES_1x.c/GLES_ext.c e instala em sim-probe/brew-sim-zeebo/apps/ogles_demo_02/.
# O demo original chama IGL_Init/IEGL_Init (stubs aqui); o caminho do port e EGL_Init/GLES_Init (zglw.c devolve 0).
set -eu
HERE=$(cd "$(dirname "$0")/.." && pwd)
SDKX=${SDKX:-$HOME/projects/zeebo-emulator/research/docs/sdk-extract/Zeebo SDK + BREW SDK 4.0.2 + BREW MP SDK/BREW-Simulator-brew_sdk/brew_sdk}
V=${VENDOR:-$HOME/projects/zeebo_demoscene/vendor}
SIM=${SIM:-$HOME/projects/zeebo-emulator/research/sim-probe/brew-sim-zeebo}
W=${W:-${TMPDIR:-/tmp}/ogles_x86}; mkdir -p "$W/ci" "$SIM/apps/ogles_demo_02"
D="$SDKX/sdk/examples/ogles_demo_02"
ln -sf "$SDKX/sdk/inc/AEEStdLib.h" "$W/ci/AEEstdlib.h"   # o demo inclui com minusculas
INC=(-I"$W/ci" -I"$V/shadow40/inc" -I"$SDKX/sdk/inc" -I"$SDKX/inc" -I"$SDKX/sdk/src" -I"$V/inc" -I"$V/brew40/sdk/inc/gles/gles_1_1" -I"$V/brew40/sdk/inc/gles" -I"$D")
F=(-O0 -g -fpermissive -w -fcommon -fno-stack-protector -fno-strict-aliasing -mno-sse -mno-sse2 -DUSES_BREW -DAEE_SIMULATOR -DWIN32)
CC=i686-w64-mingw32-gcc; CXX=i686-w64-mingw32-g++
for s in AEEModGen AEEAppGen; do $CC -c "${F[@]}" "${INC[@]}" "$SDKX/sdk/src/$s.c" -o "$W/$s.o"; done
for s in ogles_demo_02 cube tga_image; do $CXX -c "${F[@]}" -fno-exceptions -fno-rtti "${INC[@]}" "$D/$s.cpp" -o "$W/$s.o"; done
printf 'void IGL_Init(void*p){(void)p;}\nvoid IEGL_Init(void*p){(void)p;}\n' > "$W/stubs.c"; $CC -c "$W/stubs.c" -o "$W/stubs.o"
$CC -c -O2 -Wall "$HERE/glshim/zglw.c" -o "$W/zglw.o"
$CXX -shared -static-libgcc -static-libstdc++ -Wl,--export-all-symbols -Wl,--enable-auto-import \
    -o "$SIM/apps/ogles_demo_02/ogles_demo_02.dll" "$W"/*.o -lgdi32 -luser32 -lopengl32
cp "$D"/*.tga "$D/ogles_demo_02.bid" "$SIM/apps/ogles_demo_02/"; cp "$SDKX/sdk/examples/ogles_demo_02.mif" "$SIM/apps/"
echo "ok: $SIM/apps/ogles_demo_02/ogles_demo_02.dll"
