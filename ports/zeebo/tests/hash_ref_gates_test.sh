#!/bin/bash
# Falhas induzidas dos gates de hash_ref.sh, sem rodar o zeebx: cada caso aponta HASH_REF_BUILD para
# uma pasta temporaria e confere o codigo de saida (todos saem antes de qualquer execucao do jogo).
#   bash ports/zeebo/tests/hash_ref_gates_test.sh
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
H=$HERE/../tools/hash_ref.sh
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
fails=0
expect() { # nome codigo-esperado comando...
    local name=$1 want=$2; shift 2
    local got
    "$@" >/dev/null 2>&1
    got=$?
    if [ "$got" != "$want" ]; then echo "FALHA: $name (saida $got, esperado $want)"; fails=$((fails + 1)); fi
}

# a) PTBR=1 sem o pak: recusa (5), em vez de medir sem textura PT-BR contra a referencia com ela
mkdir "$T/a"; : > "$T/a/sa1g.mod"
expect "PTBR=1 sem pak" 5 env HASH_REF_BUILD="$T/a" PTBR=1 bash "$H" check

# b) HASH_REF_STRICT=1 sem carimbo .debug_title: recusa (4)
mkdir "$T/b"; : > "$T/b/sa1g.mod"
expect "STRICT sem carimbo" 4 env HASH_REF_BUILD="$T/b" HASH_REF_STRICT=1 bash "$H" check

# c) carimbo diferente de DEBUG_TITLE=0 (build normal): recusa (4) mesmo sem STRICT
mkdir "$T/c"; : > "$T/c/sa1g.mod"; sleep 0.05; echo "DEBUG_TITLE=" > "$T/c/.debug_title"
expect "carimbo DEBUG_TITLE vazio" 4 env HASH_REF_BUILD="$T/c" bash "$H" check

# d) so existe a copia escondida do pak (execucao morta): o pak volta ao lugar antes do gate
mkdir "$T/d"; : > "$T/d/sa1g.mod"; echo pak > "$T/d/sa1_tex_ptbr.pak.hash_hold"
expect "recuperacao do .hash_hold" 4 env HASH_REF_BUILD="$T/d" HASH_REF_STRICT=1 PTBR=1 bash "$H" check
if [ ! -f "$T/d/sa1_tex_ptbr.pak" ] || [ -f "$T/d/sa1_tex_ptbr.pak.hash_hold" ]; then
    echo "FALHA: .hash_hold nao foi devolvido"; fails=$((fails + 1))
fi

# e) uso invalido
mkdir "$T/e"; : > "$T/e/sa1g.mod"; echo "DEBUG_TITLE=0" > "$T/e/.debug_title"
expect "subcomando invalido" 2 env HASH_REF_BUILD="$T/e" bash "$H" nada

[ "$fails" = 0 ] && echo "hash_ref_gates: ok" || { echo "$fails falhas"; exit 1; }
