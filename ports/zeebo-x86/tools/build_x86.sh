#!/bin/bash
# Constroi build/zeebo-x86/sa1g.dll: compila o jogo (game.mk) e o applet (Makefile) com o toolchain falso e liga.
set -euo pipefail
HERE=$(cd "$(dirname "$0")/.." && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
export PATH=$HERE/toolchain/bin:$PATH
"$HERE/toolchain/mkinc.sh"
J=${JOBS:-6}
X=$ROOT/build/zeebo-x86/game; XB=$ROOT/build/zeebo-x86/applet
mkdir -p "$X" "$XB"
[ -d "$X/rebased" ] || cp -a "$ROOT/build/zeebo/game/rebased" "$ROOT/build/zeebo/game/patched" "$X/"
cd "$ROOT/ports/zeebo"
make -s -f game.mk -f ../zeebo-x86/print.mk OUT="$X" printobjs > "$X/objs.txt"
make -s -f game.mk -f ../zeebo-x86/print.mk OUT="$X" printprogs > "$X/progs.txt"
make -f game.mk OUT="$X" -k -j"$J" all > "$X/make_last.log" 2>&1 || true   # zdups/zovlstubs falham (ARM): o link_x86 refaz
make -f game.mk OUT="$X" "$X/obj/zxmtrx.o" >> "$X/make_last.log" 2>&1
AO=$(make -s objs BUILD="$XB" AUDIO=${AUDIO:-1})
make -k -j"$J" BUILD="$XB" AUDIO=${AUDIO:-1} $AO > "$XB/make_last.log" 2>&1
"$HERE/tools/link_x86.sh"
