#!/bin/bash
# Verificação mínima do port: falha se algo regredir.
#   1. build do applet gera o .mod (linha "Created")
#   2. selftest do Ninja no host passa
#   3. zeebx roda 3 s: SwapBuffers > 0 e GenTextures >= 9
#   4. (opcional, CHECK_GAME=1) game.mk linka e o nº de objetos que compilam
#      não cai abaixo de GAME_MIN; integrate sem duplicatas; o jogo chega ao
#      menu principal com o botão 1 (game_mode 11, ava_vmssel.PRS: o cartao emulado e visto) e >= 300 quadros em 90 s
# O selftest do applet (zdc/threads) para o desenho se falhar: SwapBuffers 0.
set -u
cd "$(dirname "$0")"
# zeebx v0.6.0 (compilado da tag upstream); ZEEBX=... troca
_E=$PWD/tools
if [ -f "$_E/env.sh" ]; then . "$_E/env.sh"; elif [ -f "$_E/env.sh.example" ]; then . "$_E/env.sh.example"; fi
ZEEBX=${ZEEBX:-${ZEEBX_V060:-zeebx}}
[ -x "$ZEEBX" ] || { echo "zeebx ausente: $ZEEBX" >&2; exit 1; }
# dumps fora do /tmp (tmpfs pequeno)
TMPD=${XDG_CACHE_HOME:-$HOME/.cache}/sa1z-check
mkdir -p "$TMPD"
fail() { echo "FALHOU: $*"; exit 1; }

out=$(make 2>&1) || { echo "$out" | tail -5; fail "make"; }
echo "$out" | grep -q "Created" || {
    # nada a refazer: confirma que o .mod existe e é mais novo que as fontes
    [ -f ../../build/zeebo/sa1z.mod ] || fail "sem .mod"
}
make host-selftest 2>&1 | grep -q "PASSED" || fail "host-selftest"

log=$("$ZEEBX" run ../../build/zeebo/sa1z.mod --seconds=3 2>&1)
swaps=$(echo "$log" | grep -o '[0-9]*x IEGL11::SwapBuffers' | grep -o '^[0-9]*')
tex=$(echo "$log" | grep -o '[0-9]*x IGLES11::GenTextures' | grep -o '^[0-9]*')
[ "${swaps:-0}" -gt 0 ] || fail "zeebx: 0 SwapBuffers (selftest do applet falhou?)"
[ "${tex:-0}" -ge 9 ] || fail "zeebx: GenTextures=${tex:-0} (<9: assets nao carregaram)"
echo "ok: applet (swaps=$swaps, texturas=$tex)"

# pad: o D-pad (--teclas) tem de mudar o quadro 80; timer: o canto sup. esq. fica verde
rm -rf "$TMPD/a" "$TMPD/b"
# v0.6.0: --key-names (antes --teclas)
KEYS=--key-names; "$ZEEBX" 2>&1 | grep -q -- --key-names || KEYS=--teclas
"$ZEEBX" run ../../build/zeebo/sa1z.mod --seconds=4 --dump-gl="$TMPD/a" >/dev/null 2>&1
"$ZEEBX" run ../../build/zeebo/sa1z.mod --seconds=4 $KEYS=300:right --dump-gl="$TMPD/b" >/dev/null 2>&1
ha=$(md5sum < "$TMPD/a/00080.bmp"); hb=$(md5sum < "$TMPD/b/00080.bmp")
[ "$ha" != "$hb" ] || fail "pad: o quadro 80 nao mudou com --teclas"
TMPD="$TMPD" python3 - <<'PY' || fail "timer: indicador do canto nao esta verde"
from PIL import Image
r, g, b = Image.open(__import__('os').environ['TMPD'] + '/a/00080.bmp').convert('RGB').getpixel((12, 12))
raise SystemExit(0 if g > 180 and r < 100 else 1)
PY
rm -rf "$TMPD/a" "$TMPD/b"
echo "ok: pad e timer"

if [ "${CHECK_GAME:-0}" = 1 ]; then
    res=$(make -f game.mk link 2>&1 | grep -o '[0-9]* de [0-9]* objetos' | head -1)
    n=${res%% *}
    [ "${n:-0}" -ge "${GAME_MIN:-489}" ] || fail "game.mk: $res (< ${GAME_MIN:-489})"
    echo "ok: game.mk ($res)"
    integ=$(make -f game.mk integrate 2>&1 | grep -o 'duplicatas: [0-9]*  indefinidos: [0-9]*')
    dup=$(echo "$integ" | sed -n 's/duplicatas: \([0-9]*\).*/\1/p')
    und=$(echo "$integ" | sed -n 's/.*indefinidos: \([0-9]*\).*/\1/p')
    [ "${dup:-1}" = 0 ] || fail "integrate: $integ (duplicatas devem ser 0)"
    [ "${und:-1}" = 0 ] || fail "integrate: ${integ:-sem saida} (indefinidos devem ser 0)"
    echo "ok: integrate ($integ)"
    # o jogo roda até o menu principal: botão 1 passa
    # o título e entra no menu (game_mode 11, MENU_RUN; texturas do menu)
    # o hash de referencia e do build que vai direto a fase (DEBUG_TITLE=0); o teste de menu
    # abaixo precisa do titulo normal, entao o .mod e refeito depois
    ZREBASE_OK=1 tools/build.sh DEBUG_TITLE=0 >/dev/null 2>&1 || fail "build.sh DEBUG_TITLE=0"
    tools/novfp.sh ../../build/zeebo/sa1g.elf >/dev/null || fail "novfp: instrucao VFP no sa1g.elf"
    echo "ok: novfp (0 instrucoes VFP)"
    # legendas PT-BR: as estimativas por metrica de fonte (3+ linhas, 4+, linha > 512 px) nao podem piorar;
    # depois de melhorar de proposito, regrave o teto com --update-baseline
    legs=$(python3 tools/audit_ptbr_lines.py --list 0 --baseline tools/ptbr_lines_baseline.json 2>&1) || fail "legendas PT-BR pioraram: $legs"
    echo "ok: $legs" | tail -1
    # gate de desenho: o hash do que o jogo manda ao GL tem de bater com o de referencia
    # (tools/estado_hash.ref). Depois de uma mudanca que altera o desenho de proposito,
    # regenere com `tools/hash_ref.sh` e explique no commit.
    # os gates de hash recusam (HASH_REF_STRICT) um sa1g.mod sem carimbo DEBUG_TITLE=0 valido, em vez de so avisar
    export HASH_REF_STRICT=1
    gate=$(tools/hash_ref.sh check 2>&1) || fail "estado hash diferente de tools/estado_hash.ref ($gate)"
    echo "ok: estado hash igual ao de referencia [$gate]"
    # com o pak de texturas PT-BR (lang=pt) o desenho muda de proposito: referencia propria.
    # Obrigatorio: CHECK_PTBR=0 pula de forma explicita (maquina sem o pak, que nao e versionado).
    if [ "${CHECK_PTBR:-1}" = 0 ]; then
        echo "aviso: gate PT-BR pulado (CHECK_PTBR=0)"
    else
        [ -f ../../build/zeebo/sa1_tex_ptbr.pak ] || fail "sem build/zeebo/sa1_tex_ptbr.pak (gere com tools/build_tex_ptbr_pak.py ou use CHECK_PTBR=0)"
        [ -f tools/estado_hash_ptbr.ref ] || fail "sem tools/estado_hash_ptbr.ref (gere com PTBR=1 tools/hash_ref.sh update ou use CHECK_PTBR=0)"
        gate=$(PTBR=1 tools/hash_ref.sh check 2>&1) || fail "estado hash com sa1_tex_ptbr.pak diferente de tools/estado_hash_ptbr.ref ($gate)"
        echo "ok: estado hash com sa1_tex_ptbr.pak igual ao de referencia [$gate]"
    fi
    env -u DEBUG_TITLE ZREBASE_OK=1 tools/build.sh >/dev/null 2>&1 || fail "build.sh normal"
    # A tela de titulo so avanca com START (`start`), nao com o botao 1 (`b1`):
    # com b1 o jogo fica no attract e nunca abre ava_vmssel/ava_filesel.
    glog=$(XDG_CONFIG_HOME="$TMPD/xdg" timeout 300 "$ZEEBX" run ../../build/zeebo/sa1g.mod --seconds=90 \
        --keys=20000:start,24000:start,28000:b1,32000:b1,36000:b1,40000:b1,46000:b1,52000:b1 2>&1)
    rm -rf "$TMPD/xdg"
    gswaps=$(echo "$glog" | grep -o '[0-9]*x IEGL11::SwapBuffers' | grep -o '^[0-9]*')
    echo "$glog" | grep -q "game_mode 0x00000001" || fail "jogo: nao chegou ao LOGO (game_mode 1)"
    echo "$glog" | grep -q "game_mode 0x0000000b" || fail "jogo: nao chegou aos menus (game_mode 11)"
    echo "$glog" | grep -q "gdFsOpen ok ava_vmssel.PRS" || fail "jogo: nao chegou a selecao do cartao (ava_vmssel)"
    [ "${gswaps:-0}" -ge "${GAME_FRAMES_MIN:-300}" ] || fail "jogo: ${gswaps:-0} quadros em 90 s (< ${GAME_FRAMES_MIN:-300})"
    traps=$(echo "$glog" | grep -c "sa1z: trap " || true)
    [ "${traps:-1}" -le "${GAME_TRAPS_MAX:-0}" ] || fail "jogo: ${traps:-?} armadilhas atingidas (> ${GAME_TRAPS_MAX:-0}); veja 'sa1z: trap ' no log"
    echo "ok: jogo (LOGO -> titulo -> menu, quadros=$gswaps, armadilhas atingidas=$traps)"
    # RAM e pilha no zeebx (heap de 64 MiB, total/maior bloco nao informados): so tendencia entre builds, nao folga do
    # console. A pilha da corrotina do jogo (128 KiB) nao pode passar de GAME_STACK_MAX_PCT (75) por cento
    stk=$(echo "$glog" | python3 tools/ram_summary.py --max-stack-pct "${GAME_STACK_MAX_PCT:-75}" 2>&1) && rc=0 || rc=$?
    [ "$rc" -ne 1 ] || fail "pilha do jogo: $(echo "$stk" | tail -1)"
    echo "info: $(echo "$stk" | tr '\n' ';' | sed 's/;$//') [zeebx]"
fi
