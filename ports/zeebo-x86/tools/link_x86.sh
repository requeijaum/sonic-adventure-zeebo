#!/bin/bash
# Liga o sa1g (applet + jogo) numa DLL i686 para o BREW Simulator.
# Pre-requisitos (ver README): toolchain/bin no PATH (arm-none-eabi-* -> mingw), game.mk e o Makefile do port
# compilados com OUT/BUILD em build/zeebo-x86 (tools/build_x86.sh faz tudo).
set -euo pipefail
HERE=$(cd "$(dirname "$0")/.." && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
export PATH=$HERE/toolchain/bin:$PATH
X=$ROOT/build/zeebo-x86/game
XB=$ROOT/build/zeebo-x86/applet
OUTDLL=${OUTDLL:-$ROOT/build/zeebo-x86/sa1g.dll}
NM=arm-none-eabi-nm; OBJCOPY=arm-none-eabi-objcopy; LD=arm-none-eabi-ld
CC=i686-w64-mingw32-gcc

# 1. duplicatas entre programas (trampolim x86) e zdups.o
PROGS=$(tr '\n' ' ' < "$X/progs.txt")
python3 "$HERE/tools/gen_dups_x86.py" "$X" $NM $OBJCOPY $PROGS
make -s -C "$ROOT/ports/zeebo" -f game.mk OUT="$X" "$X/obj/zdups.o"

# 2. objetos do jogo: overlays viram programas linkados (dup/), sem stubs de overlay
sed -e "s|$X/ovl/program-|$X/dup/program-|" -e '/zovlstubs\.o$/d' "$X/objs.txt" > "$X/objs_x86.txt"
for f in $(cat "$X/objs_x86.txt"); do [ -f "$f" ] || { echo "falta $f" >&2; exit 1; }; done
LG=$(arm-none-eabi-gcc -print-libgcc-file-name)
$LD -r -o "$X/game_x86.o" $(cat "$X/objs_x86.txt")
$LD -r -o "$X/full_x86.o" "$X/game_x86.o" "$LG"
python3 "$HERE/tools/alias_x86.py" "$X/full_x86.o" draw_palettes=draw_colors big_kaeru_object=frog_object \
    pad_jump_buttons_signed=pad_jump_buttons

# 3. applet: sem SDK EGL/GLES (zglw.c no lugar) e sem o que o jogo ja traz (INTEGRATE_DROP)
DROP="adx_dcd adx_dcd2 adx_dcda adx_xpnd adx_qtbl port_shim asset_adx asset_prs sdk-egl-1x sdk-gles-1x sdk-gles-ext"
GAME_YIELD="njSetTexture njSetTextureNum njSetkmTextureNum njLoadTexturePvmMemory"
mkdir -p "$XB/yield"
APPLET=()
for o in "$XB"/*.o; do
  b=$(basename "$o" .o)
  case " $DROP " in *" $b "*) continue;; esac
  $OBJCOPY $(for s in $GAME_YIELD; do printf -- '--localize-symbol=%s ' "$s"; done) --weaken-symbol=shz_xmtrx_state_ "$o" "$XB/yield/$b.o"
  APPLET+=("$XB/yield/$b.o")
done
EXTRA=("$X/obj/njmodel_arm.o" "$X/obj/lt_arm.o" "$X/obj/zxmtrx.o")
# PE: objcopy --weaken vira weak external com alias absoluto (sem reloc base, ou indefinido). Em vez de enfraquecer o jogo
# (integrate.py), o applet vem primeiro no link e --allow-multiple-definition faz o applet vencer.

# 4. shim GL + armadilhas para o que ninguem define
$CC -c -O2 -Wall -Wno-unused-parameter -o "$X/zglw.o" "$HERE/glshim/zglw.c"
$CC -c -O1 -Wall -o "$X/ztrace.o" "$HERE/ztrace.c"
LIBS="-static-libgcc -lgdi32 -luser32 -lopengl32 -lkernel32"
LINK=("${APPLET[@]}" "${EXTRA[@]}" "$X/full_x86.o" "$X/zglw.o" "$X/ztrace.o")
$CC -shared -o "$X/probe.dll" "${LINK[@]}" -nostartfiles -Wl,--image-base=0x20000000 -Wl,--allow-multiple-definition -Wl,-e,_zEntry@12 -Wl,--wrap=AEEMod_Load -Wl,--wrap=AEEClsCreateInstance -Wl,--enable-auto-import $LIBS 2> "$X/link1.err" || true
python3 "$HERE/tools/gen_traps_x86.py" "$X/ztraps_x86.c" "$X/link1.err" "${APPLET[@]}" "${EXTRA[@]}" "$X/full_x86.o"
arm-none-eabi-gcc -O1 -fno-common -w -c -o "$X/ztraps_x86.o" "$X/ztraps_x86.c"

# 5. DLL
$CC -shared -o "$OUTDLL" "${LINK[@]}" "$X/ztraps_x86.o" \
    "$HERE/tools/sa1g.def" -nostartfiles -Wl,--image-base=0x20000000 -Wl,--allow-multiple-definition -Wl,-e,_zEntry@12 -Wl,--wrap=AEEMod_Load -Wl,--wrap=AEEClsCreateInstance -Wl,--enable-auto-import $LIBS
ls -l "$OUTDLL"
