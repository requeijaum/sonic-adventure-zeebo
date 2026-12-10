# Anexo de evidências

Fatos lidos nas fontes primárias em 08/12/2026 (repo na branch `demo-attract-tests`, base `1374b2f`). Cada item diz de onde saiu; o que não foi achado está no fim.

## Fatos

**E-1 Alvos e como se constroem.** `Makefile` (linhas 572–602) declara `dc` (GCC compila as fontes e linka as imagens), `dc-disc`, `dc-check`, `native` (jogo PC headless a partir do disco), `pc` (jogo PC a partir de `orig/`, em `build/engine/`) e `play`. O port Zeebo é `ports/zeebo` (`sa1g.mod`).

**E-2 `pad_scan` tem 17 chamadores e chama `recording_update`.** `stage.c:1799, 2329, 2513, 2660, 2712`; `player/talk.c:129`; `progress/demo.c:163`; `progress/select.c:172`; `progress/title.c:792, 941, 1047, 1068, 1249, 1260, 1297, 1338`; `main.c:226`. `recording_update()` é chamado em `pad.c:240`, dentro de `pad_scan`.

**E-3 A repetição depende das chamadas a `rand`.** Comentário de `src/system/pace.c` (linhas 22–30, bloco `NONMATCHING`): "a replay stays in step only with its recording's calls to rand(). some steps call it only for what is in view, which 16:9's window widens. 60 fps splits a frame into two pictures and adds no step". A janela fica 4:3 durante demo ou gravação (`pace.c:41`).

**E-4 Infraestrutura no ryzen.** `ssh ryzen.local`: 8 núcleos (o ideapad tem 16), carga ~1,2; `/mnt/200GB` com 4,3 GB livres e `/` com 7,9 GB; `sh-elf-gcc (GCC) 16.2.0` em `/mnt/200GB/sonic-adventure-2-zeebo/tools/sh-elf/bin`; SH4ZAM em `/mnt/200GB/sonic-adventure-2-zeebo/tools/sh4zam`; Flycast compilado em `/mnt/200GB/sonic-mania-dreamcast/workspace/flycast/build/flycast` (commit `4126f14`). **Correção:** os arquivos `flycast-serial3.log` e `flycast-serial4.log` da pasta da Mania são logs comuns do Flycast (65 linhas, sem nenhuma linha de serial do jogo); não são precedente de captura de serial. O precedente real é a opção do próprio Flycast em E-15. Não há repo do SA1 nem zeebx no ryzen.

**E-5 Como a demo é montada.** `progress/demo.c`: `demos[1] = {STAGE_HIGHWAY, 0, CHARACTER_SONIC, DEMO_NO_EVENT}` (pad gravado); os pares alternam demo de evento e demo de pad gravado, e os de pad gravado são Highway/Sonic, Icecap/Tails, Mountain/Knuckles, Shelter/Amy, Windy/E-102 e Beach/Big. `demo_advance()` chama `progress_init()`, `demo_set_flags()` (`FLAG_SONIC_CLEAR_BEACH`, `FLAG_KNUCKLES_SHOVEL_CLAWS`, `FLAG_E102_BOOSTER` só para pad gravado, `FLAG_BIG_LIFE_BELT`), define `recording_kind = RECORDING_PLAY` e lê `K_SONIC.bin` para `DEMO_RECORDING`. `menu_begin()` chama `save_read()` e `save_load()` (relevante para A-9).

**E-6 A gravação.** `progress/recorder.c`, ramo `RECORDER_PLAY`: copia a amostra para `per_info[0]` (`on`, `l`, `r`, `x1`, `y1`), mantém só o botão Start físico, calcula press/release e incrementa `recording_next`; termina em `PAD_SAMPLE_END` ou `PLAY_LAST` chamando `stage_end(STAGE_END_QUIT)`. `stage.c:2405` (`stage_reset_play`) faz `srand(0)` e `recording_next = DEMO_RECORDING`. Amostra de 12 bytes (`<IHHhh`, fim com `on = 0xffffffff`). Arquivos instalados em `~/zeebo-roms-fullset/Sonic Adventure 1 (Zeebo Port)/mod/199258115/`:

| Arquivo | Bytes | Amostras | Fim em |
|---|---|---|---|
| `k_sonic.bin` | 30.972 | 2.581 | 2.580 (SHA-256 `1122c41b870f4121bc0810942c4d4ed7c139f4d9c718dc7fb2a354bba006a860`) |
| `k_miles.bin` | 39.336 | 3.278 | 3.277 |
| `k_knuck.bin` | 19.200 | 1.600 | 1.599 |
| `k_amy.bin` | 32.796 | 2.733 | 2.732 |
| `k_e102.bin` | 24.468 | 2.039 | 2.038 |
| `k_big.bin` | 52.356 | 4.363 | 4.362 |

**E-7 O `rand` é um só código.** `sdk/runtime/rand.c`: `_rnext = _rnext * 1103515245 + 12345; return (_rnext >> 16) & RAND_MAX`; `srand` grava `_rnext`; `RAND_MAX` é 32767 (`sdk/include/stdlib.h:17`); `_rnext` é `unsigned long` (32 bits no SH-4 e no ARM, 64 bits num host de 64 bits, mas só bits abaixo do 31º entram no resultado). Há 372 chamadas `rand()` em 60 arquivos de `src/`. O `frame_end` de `pace.c` decide entre 30 e 60 por segundo (`asked.rate`), e `frame_interval`/`frame_step_count` entram nessa decisão.

**E-8 O DC (GCC) já foi rodado com as gravações.** `engine/tests/dreamcast.md` (seção "Playback and geometry"): o disco de release (SH-4 GCC 16.2.0 e SH4ZAM) rodou no Flycast com BIOS HLE; o maior desvio de direção do stick foi 1 unidade de ângulo (1/65.536 de volta), 148 de 64.911 posições ativas de stick mudaram de direção, as seis gravações têm 11.845 amostras ativas, uma amostra da Amy e duas do Big mudaram, **cinco demos chegaram ao marcador de fim** e o Knuckles reiniciou depois de 1.046, 654 e 654 amostras, **tanto no build de release quanto no disco original**. O texto não diz quais duas implementações do stick foram comparadas.

**E-9 O port tem lógica condicionada a `demo_playing`.** `ports/zeebo/zlive.c:1672, 1683, 1711` (junto com `event_in_control()`), `zfpu.c:730` (`zstrip_anim_mode`), `zsys.c:342`, `zhud.c:1163`, `zaudio.c:1902`, `zthreads.c:466`; no jogo `stage.c:1026, 1299, 1397, 1705, 1956, 2499`. O roadmap (linha ~117) cita poda de `animal_step` e de badniks distantes sob `!demo_playing`, e (linha ~139) registra o risco "Divergência de determinismo nas demos attract".

**E-10 Canal de host do jogo.** `debug/host.c`: `host_snapshot_each_step` não tem chamador fora do próprio arquivo; `host_serve_request` é chamado em `system/timer.c:162` ao fim de cada render; `host_save_file` e `host_load_file` esperam um vsync por pedido, sem tempo limite (`debug/host.h`).

**E-11 Build casado e build GCC.** `SHA256SUMS` na raiz lista SHA-256 de saídas do build (por exemplo `build/1st_read/sdk/ninja/*.bin`); o cabeçalho de `dc.mk` descreve o `make dc` como "GCC's objects", e nenhum objeto SHC depende dele. O build casado (SHC) reproduz o original e não é instrumentável sem perder o casamento.

**E-12 Resultado do G0 (08/12/2026).** `g0_check_recordings.py` lê a trilha 3 do disco JP (`~/projects/sa1-zeebo/extract/jp/sa1jp_t3.bin`, 2.106 arquivos; os `K_*.BIN` ficam em `SONICADV/`) e compara com a instalação: os seis arquivos são **idênticos byte a byte** (tamanhos e SHA-256 de E-6, mais `K_MILES` `bc5d84b7b9e0…`, `K_KNUCK` `b93e74491553…`, `K_AMY` `7c033a09285a…`, `K_E102` `e7277d5295c9…`, `K_BIG` `4f16731fdf57…`). Os seis dentro de `sa1_bin.pak` da eNAND também são idênticos ao disco. `progress_init()` (`src/progress/progress.c:315`) zera `story_records`, `event_flags`, `stage_clears` e os blocos `dat_8c7a2b20/2d20/2d30/2f30` antes de `demo_set_flags()`.

**E-13 O passo lógico e o passo extra por tempo (`src/stage/stage.c`).** `stage_run_step()` (linhas 2509–2547) faz `pad_scan()` uma vez no início (o `recording_update` consome uma amostra), depois `thread_yield()`, `task_step_all()`, `collision_collide_all()`, `particle_run()`, `collision_mesh_update()` e `time_step()`. `stage_run_action()` (2551–2603) chama `stage_run_step()` `frame_step_count` vezes por quadro e **mais uma** quando, depois do primeiro passo, `timer_elapsed() >= limit` com `ACTION_LIMIT 1900.0F` (`stage.c:153`): o número de passos por quadro depende do relógio. No ramo `NONMATCHING` (usado por `make dc` e pelo port, `game.mk:62`), `stage_limit_cleared` zera o limite e `present_step()`/`present_second()` apresentam dentro do laço. As outras quatro chamadas de `pad_scan` em `stage.c` ficam em game over (1799, 2329), pausa (2660) e erro de cartão (2712), todas com `frame_step = 0` e sem passo de simulação. `stage.c` entra no port sem remendo (`gen_patch.py` não o cita).

**E-14 Como a demo de pad gravado é iniciada.** `progress/title.c:1036–1040`: o estado `TITLE_DEMO` faz `title_mode = TITLE_DONE`, libera texturas e streams, `task_destroy_all()`, `demo_advance()` e devolve `TITLE_PLAY`. `main.c:446–456` (`MENU_DEMO`, vindo do menu de propaganda) chama `demo_advance()`, `texture_load_regular(0)` e `stage_begin()`. Ao fim, `stage_run`→`STAGE_STEP_QUIT` chama `demo_next_mode()` (`main.c:260, 295`), que encadeia a demo seguinte ou volta ao menu; com `recording_kind == RECORDING_OFF` e `SECOND_OF_PAIR(demo_next)` ele avança `demo_next`. `STAGE_HIGHWAY` é 4 (`stage.h:21`) e `CHARACTER_SONIC` é 0 (`player.h:18`). A demo real vem depois de um evento (`demos[0]`, Egg Carrier, evento 27) e de um filme (`logo_step` devolve `LOGO_MOVIE` antes dos pares 0 e 6), então forçar a demo 1 a pula esses passos (A-10).

**E-15 O Flycast tem serial para a saída padrão e servidor GDB.** `core/hw/sh4/modules/serial.cpp:447–461`: com `config::SerialConsole` os bytes do SCIF são escritos por `::write(tty, …)`; a opção é `Debug.SerialConsoleEnabled` (`cfg/option.cpp:132`, rótulo "Dump the Dreamcast serial console to stdout" em `ui/settings.cpp:78`) e aceita `-config seção:chave=valor`. Registros do SCIF em `sh4_mmr.h` (físicos): `SCSMR2` `0x1FE80000`, `SCBRR2` `0x1FE80004`, `SCSCR2` `0x1FE80008`, `SCFTDR2` `0x1FE8000C`, `SCFSR2` `0x1FE80010`. `updateBaudRate()` (`serial.cpp:130`): `bauds = SH4_MAIN_CLOCK / 4 / (SCBRR2 + 1) / 32 / (1 << (CKS * 2))`, quadro de 10 bits com 8 dados e 1 parada. Há servidor GDB (`core/debug/gdb_server.cpp`, `config::GDBPort`). O binário aceita `-config` e `-help`.

## O que não foi achado

- ~~Procedência dos `K_*.BIN`~~: resolvida em E-12 (idênticos ao disco JP; os arquivos ficam em `SONICADV/`, por isso o `orig/` extraído não os mostra). Resta saber se o disco **internacional** tem gravações diferentes (não verificado).
- **Qual das cinco chamadas de `pad_scan` em `stage.c` é a do laço de ação** durante a demo (A-1) e se há mais de uma por passo.
- **Quais duas implementações** o teste de stick comparou (E-8), e o critério de "amostra ativa" (a contagem de amostras com `x1` ou `y1` diferente de zero nos seis arquivos instalados dá 12.145, não 11.845).
- Se o Flycast desta máquina, sob display virtual, entrega o serial do SA1 na saída padrão: só se leu o código (E-15), nada foi executado (A-4, D-4). O alias P4 `0xFFE8xxxx` e a posição do bit de FIFO vazio vêm do manual do SH7750, não do Flycast.
- Se `zeebx run --serial=ARQUIVO` recebe todas as chamadas `DBGPRINTF` do `.mod` (a skill do SA2 diz que dá o log completo com tempo; não testado no SA1; A-11).
- Qualquer **traço por passo** existente hoje em PC, DC ou ZEEBO: não há.
- Se o `play` (PC) usa a mesma duração de demo e a mesma janela 4:3.
- A causa do desvio. Nada neste anexo a demonstra; a tabela de hipóteses em `ARCHITECTURE.md` é conjectura até o G4.
