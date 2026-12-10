#!/bin/bash
# Roda a demo N (impar: 1,3,5,7,9,11) no PC nativo com traco. O jogo comeca na demo SA1_TRACE_DEMO do build (1);
# o gdb troca demo_next na primeira chamada de demo_advance, sem recompilar.
# uso: run_pc_demo.sh N SAIDA.trace [VSYNCS]
set -eu
N=$1; OUT=$2; V=${3:-12000}
ROOT=$HOME/projects/sonic-adventure-zeebo
DISC=$(dirname "$(realpath "$ROOT/orig/1ST_READ.BIN")")
W=$(mktemp -d "${TMPDIR:-/tmp}/pcdemo.XXXXXX")
: > "$W/settings.txt"
export SA1_TRACE_FILE="$OUT"
rm -f "$OUT"
cd "$ROOT"
if [ "$N" = 1 ]; then
    nice -n 19 ${PLAY:-build/engine/native_trace/play} --card "$W/card.bin" --settings "$W/settings.txt" "$DISC" "$V" > "$W/run.log" 2>&1
else
    nice -n 19 gdb -q -batch -ex 'handle SIGSEGV stop nopass' -ex 'tbreak demo_advance' -ex run \
        -ex "set var demo_next = $N" -ex continue \
        --args ${PLAY:-build/engine/native_trace/play} --card "$W/card.bin" --settings "$W/settings.txt" "$DISC" "$V" > "$W/run.log" 2>&1
fi
grep -v '^sa1: stub' "$W/run.log" | tail -2 | cut -c1-160
rm -rf "$W"
