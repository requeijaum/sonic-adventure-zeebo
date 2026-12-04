#!/bin/bash
# Marcadores dos fixes do upstream (reshaped/sonic-adventure) que o port aplicou no fonte do decomp. Falha se um
# merge/rebase/format os perder: sem o fix o jogo volta a estourar a pilha ou a derreferenciar NULL.
#   bash ports/zeebo/tests/upstream_fixes_test.sh
# Ver ports/zeebo/docs/upstream-sync.md para a origem de cada um.
set -u
R=$(cd "$(dirname "$0")/../../.." && pwd)
fails=0
need() { # descricao arquivo padrao [vezes]
    local n
    n=$(grep -c -- "$3" "$R/$2" 2>/dev/null || true)
    if [ "${n:-0}" -lt "${4:-1}" ]; then
        echo "FALHA: $1 ($2: '$3' aparece ${n:-0}x, esperado >= ${4:-1})"
        fails=$((fails + 1))
    fi
}
# 4d0154c: player_collide_world/pinball estouravam candidates[16] (o 21o objeto sobrescrevia o PR salvo)
need "NEAR_OBJECTS 64 sob NONMATCHING" src/player/player.c '^#define NEAR_OBJECTS 64'
need "dois arrays por funcao usam NEAR_OBJECTS" src/player/player.c 'struct world_object \(candidates\|sorted\)\[NEAR_OBJECTS\]' 4
need "as duas buscas param na lista cheia" src/player/player.c 'if (count == NEAR_OBJECTS)' 2
# 3f6e72d: pular a cutscene do Egg Hornet (EV0008/EV0034) deixava o mover derreferenciar o work nulo da garra
need "mover encerra quando o alvo morre" events/shared/mover.c 'move->target->work == NULL'
need "mover encerra quando a base de um follow morre" events/shared/mover.c 'move->base->work == NULL'
[ "$fails" = 0 ] && echo "upstream_fixes: ok" || { echo "$fails falhas"; exit 1; }
