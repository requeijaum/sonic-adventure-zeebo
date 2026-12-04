#!/bin/bash
# Gate de desenho contra uma referencia versionada. `check` roda o sa1g.mod atual e
# compara os "estado hash" (hash rolante do que o jogo manda ao GL, a cada 64 quadros)
# com tools/estado_hash.ref; `update` regrava a referencia. Entrada fixa (KEYS) e
# --seconds=100: a sequencia e deterministica. Nao cobre logica fora do desenho.
set -eu
D=$(cd "$(dirname "$0")" && pwd)
R=$D/../../..
_E=$(cd "$(dirname "$0")" && pwd)/
[ -f "$_E/env.sh" ] && . "$_E/env.sh" || . "$_E/env.sh.example"
Z=${ZEEBX:-$ZEEBX_COPYTEX}
K=${KEYS:-14000:down,14500:down,15000:down,20000:b1}
# HASH_REF_BUILD troca a pasta do build (padrao build/zeebo); os testes de falha induzida usam uma pasta vazia.
B=${HASH_REF_BUILD:-$R/build/zeebo}
# O gate so vale com um sa1g.mod DEBUG_TITLE=0 (outra build da outra cena e da "DIFERENTE").
# tools/build.sh grava build/zeebo/.debug_title ao fim de uma build boa. Sem o arquivo, ou com
# o .mod mais novo que ele (feito por fora do build.sh), nao da para saber: avisa e segue;
# HASH_REF_STRICT=1 transforma o aviso em erro.
guard() {
    local s=$B/.debug_title m=$B/sa1g.mod
    if [ ! -f "$s" ] || [ "$m" -nt "$s" ]; then
        echo "hash_ref: nao da para confirmar que o sa1g.mod e DEBUG_TITLE=0 (sem carimbo valido; rebuild com tools/build.sh DEBUG_TITLE=0)" >&2
        [ -z "${HASH_REF_STRICT:-}" ] || exit 4
    elif [ "$(cat "$s")" != "DEBUG_TITLE=0" ]; then
        echo "hash_ref: o sa1g.mod foi feito com $(cat "$s"); o gate exige DEBUG_TITLE=0. Rebuild: tools/build.sh DEBUG_TITLE=0 (depois o build normal)." >&2
        exit 4
    fi
}
# O pak de texturas PT-BR muda o desenho de proposito (lang=pt). Padrao: o gate o esconde (mede o codigo,
# referencia estado_hash.ref). PTBR=1 mantem o pak e usa estado_hash_ptbr.ref.
PAK=$B/sa1_tex_ptbr.pak
# Uma execucao morta (kill -9, queda) entre o mv e o trap deixa o pak PT-BR escondido, e o proximo gate mediria
# sem ele. Se so existe a copia escondida, devolve antes de qualquer coisa.
if [ -f "$PAK.hash_hold" ] && [ ! -f "$PAK" ]; then
    mv "$PAK.hash_hold" "$PAK"
    echo "hash_ref: aviso: recuperei $PAK de uma execucao interrompida" >&2
fi
REF=$D/estado_hash.ref
[ -z "${PTBR:-}" ] || REF=$D/estado_hash_ptbr.ref
# PTBR=1 sem o pak mediria o desenho sem textura PT-BR contra a referencia com ela: recusa em vez de
# reportar uma diferenca sem explicacao (ou, pior, uma igualdade enganosa).
if [ -n "${PTBR:-}" ] && [ ! -f "$PAK" ]; then
    echo "hash_ref: PTBR=1 exige $PAK (gere com tools/build_tex_ptbr_pak.py)" >&2
    exit 5
fi
if [ -n "${PTBR:-}" ]; then MODE="com sa1_tex_ptbr.pak"; else MODE="sem sa1_tex_ptbr.pak"; fi
with_pak_hidden() {
    if [ -z "${PTBR:-}" ] && [ -f "$PAK" ]; then
        mv "$PAK" "$PAK.hash_hold"
        trap 'mv "$PAK.hash_hold" "$PAK" 2>/dev/null || true' EXIT
    fi
}
cur() {
    local d out
    d=$(mktemp -d)
    out=$(cd "$d" && XDG_CONFIG_HOME="$d" timeout 300 "$Z" run "$B/sa1g.mod" --seconds=100 --keys="$K" 2>&1 |
        grep -aE 'estado hash|frames presented' | sed 's/^ *//') || true
    rm -rf "$d"
    printf '%s\n' "$out"
}
case "${1:-check}" in
update) guard; with_pak_hidden; cur > "$REF"; wc -l "$REF" ;;
check)
    guard
    with_pak_hidden
    if diff <(cur) "$REF" > /dev/null; then echo "hash_ref: IGUAL ($MODE)"; else echo "hash_ref: DIFERENTE ($MODE)" >&2; exit 1; fi ;;
*) echo "uso: hash_ref.sh [check|update]" >&2; exit 2 ;;
esac
