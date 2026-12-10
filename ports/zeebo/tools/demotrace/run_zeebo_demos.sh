#!/bin/bash
# Roda as demos de pad gravado no Zeebo (zeebx) com traco: um build por demo (TRACE_DEMO=N), roda, extrai.
# No fim restaura o build normal e confere o hash. Serial: um de cada vez (o build.sh usa flock).
# uso: run_zeebo_demos.sh "1 3 5 7 9 11" [SEGUNDOS]
set -u
LIST=${1:-"1 3 5 7 9 11"}; SEC=${2:-110}
ROOT=$HOME/projects/sonic-adventure-zeebo
S=$HOME/.hermes/cache/scratch/trace
ZEEBX=$HOME/projects/zeebx-emu-copytex/target/release/zeebx
mkdir -p "$S/zeebo"
cd "$ROOT"
for n in $LIST; do
    echo "== demo $n: build $(date +%H:%M:%S)"
    TRACE=1 TRACE_DEMO=$n AUDIO=1 nice -n 19 ports/zeebo/tools/build.sh DEBUG_TITLE=0 > "build/trace_build_zeebo_$n.log" 2>&1 || { echo "build falhou (demo $n)"; continue; }
    echo "== demo $n: rodando $(date +%H:%M:%S)"
    rm -f "$S/zeebo/z$n.serial"
    XDG_CONFIG_HOME="$S/cfg$n" nice -n 19 timeout $((SEC * 3 + 120)) "$ZEEBX" run build/zeebo/sa1g.mod --seconds="$SEC" --serial="$S/zeebo/z$n.serial" > "$S/zeebo/z$n.out" 2>&1
    python3 ports/zeebo/tools/demotrace/extract_serial.py "$S/zeebo/z$n.serial" "$S/zeebo" --prefix "zd$n" | head -3 | cut -c1-230
    rm -f "$S/zeebo/z$n.serial" "$S/zeebo/z$n.out"
done
echo "== restaurando o build normal $(date +%H:%M:%S)"
env -u TRACE -u TRACE_DEMO -u DEBUG_TITLE AUDIO=1 nice -n 19 ports/zeebo/tools/build.sh > build/restore_normal.log 2>&1 || echo "restauracao falhou"
sha256sum build/zeebo/sa1g.mod | cut -c1-16
echo "fim $(date +%H:%M:%S)"
