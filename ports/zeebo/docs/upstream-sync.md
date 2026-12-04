# Sincronia com o upstream (reshaped/sonic-adventure)

O port parte do decomp de Kyle Mayer (`reshaped/sonic-adventure`). Base do port: `004279f` (2026-11-20, "Adds faster
trig, clean fps counter, bug fixes"), gravada em `ports/zeebo/tools/upstream.base`. O upstream tem **3 commits** depois
dela (consulta de 04/12/2026). `ports/zeebo/tools/upstream_check.sh --add --fetch` repete a consulta: cria o remoto
local `upstream` (só leitura, sem push) e lista, por commit, quantos arquivos tocam código de jogo, engine ou outros.

| Commit | Data | O que é | Estado no port |
|---|---|---|---|
| `4d0154c` Various bugfixes | 28/11 | 48 arquivos: docs, CI, engine DC/PC, `shckit`, anotações `@asm` e **um fix de jogo em `src/player/player.c`** | só o `player.c` foi aplicado (abaixo); o resto não se aplica (tabela abaixo) |
| `b6a832f` Bump sh4zam to v0.11.0 | 29/11 | 3 arquivos: 1 de engine e 2 de outros (não li os diffs; `upstream_check.sh` mostra 0 arquivos de jogo) | não se aplica ao código de jogo; o port usa o SH4ZAM em software, com cópia própria (`ports/zeebo/ninja/ninja_zam.h`) |
| `3f6e72d` Fix a crash when skipping the Egg Hornet aftermath cutscene (#5) | 29/11 | `events/shared/mover.c` (+51 linhas, sob `NONMATCHING`) | aplicado tal como no upstream |

## O que foi aplicado

- **`4d0154c`, `src/player/player.c`:** `player_collide_world` e `player_collide_pinball` escreviam além de
  `candidates[16]` quando mais de 16 objetos do mundo passavam nos testes. O 21º sobrescreve o PR salvo (a função retorna
  para um endereço lixo) e os `sorted[]` estouram dentro de `candidates`. Com `NONMATCHING` o array passa a `NEAR_OBJECTS 64`
  e o laço para na lista cheia; sem `NONMATCHING` (build que reproduz os bytes do disco) nada muda. Custo: `world_object` tem
  12 B no ARM, então o frame sobe de 2×16×12 = 384 B para 2×64×12 = 1.536 B por chamada, contra a pilha de 128 KiB da
  corrotina do jogo (`check.sh` mede o pico e reprova acima de 75%).
- **`3f6e72d`, `events/shared/mover.c`:** pular a cutscene do Egg Hornet (EV0008/EV0034) com Start durante o seguimento da
  garra deixava o movimento incompleto quando o script matava a garra; o passo seguinte do mover lia o `work` nulo
  (offset `0x20`). Agora um mover cujo alvo, ou a base de um follow, perdeu o `work` passa ao modo `_END` do próprio passo.
  O jogo original não tem skip; o skip é do port do upstream e o nosso build também o tem (`src/event/skip.c`).

`ports/zeebo/tests/upstream_fixes_test.sh` (no `host-selftest`) falha se esses marcadores sumirem do fonte num merge,
rebase ou reformatação.

## O que não se aplica ao Zeebo

Todos os demais arquivos de `4d0154c` são do build que reproduz o binário do Dreamcast byte a byte ou dos backends DC/PC
do upstream:

| Arquivos | Natureza |
|---|---|
| `sdk/ninja/njModelS.c`, `njSprite.src`, `kmasm_kamui_lib.src`, `sdk/shinobi/{gdc_lib,kcfg,sg_syf2,syIntIsr,sybtfl}.src`, `src/draw/model.src`, `src/system/cache.src`, `modules/movie/sdk/mpvasec.src` | só anotações `; @asm ...` e comentários de evidência do assembler SH-4; o port não monta esses `.src` |
| `config/1st_read/order.txt`, `config/gcc.mk`, `dc.mk`, `Makefile` | ordem de link e contratos do build DC |
| `engine/dc/*`, `engine/native/*`, `engine/pc/*`, `engine/sa1/movie.c`, `engine/tests/*` | backends Dreamcast e PC do upstream; o Zeebo tem os seus em `ports/zeebo/` |
| `sdk/include/ninja.h` | só comentário |
| `sdk/include/ninja_zam.h` | troca `shz_vec3_deref(p) = v;` por `*p = shz_vec3_to(NJS_POINT3, v);` (muda a cópia que o GCC gera para SH-4). Equivalente em valor; o port usa a própria `ports/zeebo/ninja/ninja_zam.h` (que ainda tem a forma antiga) |
| `tools/shckit/*`, `tools/*`, `tests/*`, `.github/*`, `*.md` | ferramentas, testes e documentação do upstream |

## Como repetir

    ports/zeebo/tools/upstream_check.sh --add --fetch     # novos commits do upstream desde a base
    bash ports/zeebo/tests/upstream_fixes_test.sh         # os fixes continuam no fonte?

Ao aplicar um commit novo: aplicar só os arquivos de jogo (`git apply --include=<arquivo> <patch>`), rodar `make lint`,
`AUDIO=1 CHECK_GAME=1 ports/zeebo/check.sh` e atualizar esta tabela e `upstream.base`. Os patches vêm de
`https://github.com/reshaped/sonic-adventure/commit/<hash>.patch`.
