# Relatório de débito técnico — Sonic Adventure → Zeebo (26/11/2026)

Escopo: `ports/zeebo` (branch `zeebo-port`, HEAD `0a805ea`, árvore limpa salvo `todo.md`, `sa1n.bmp` e
`handoff-2026-11-25.md`, não rastreados por decisão do Rafael).
Método: consolida `debito-tecnico-2026-11-25.md` (D1–D14), `debito-tecnico-lod-draw-distance-2026-11-25.md`,
`todo.md` e `roadmap-ate-o-titulo.md`, e **reverifica contra o repositório de hoje** o que dava para
reverificar sem compilar. Cada item marca: [MEDIDO hoje] / [LIDO no código] / [DOS DOCS, não reverificado].
Este arquivo não substitui os dois relatórios de 25/11; ele diz o que ainda está aberto e quem pode pegar.

## 1. Regras para qualquer agente que pegar este relatório

1. Ler `ports/zeebo/docs/handoff-2026-11-25.md` e a seção "Atualização 2026-11-26" do `roadmap-ate-o-titulo.md` antes de mexer.
2. Um item por vez; um commit de código por item verificado, depois um commit de docs.
   **Não commitar** `todo.md`, `sa1n.bmp` nem docs não pedidos (regra do Rafael).
3. Gates que valem sempre (`todo.md`, "Regras que valem sempre"): `752/752` objetos, `duplicatas: 0`, `host-selftest`,
   `novfp`, `hash_ref` IGUAL. Release = `AUDIO=1 LC_ALL=C tools/build.sh`. `hash_ref` só com `DEBUG_TITLE=0`.
4. **Autorização explícita do Rafael** para qualquer ação destrutiva (apagar cache/objetos, branches, 7z existentes).
   Não alterar `~/SA1-Zeebo-alpha-20261125-3cde956.7z`; versões novas saem com outro nome.
5. Clean-room: não copiar código Qualcomm/Sega; o port só estuda e reimplementa.
6. Disco `/` a 97% (14 GB livres) [MEDIDO hoje]. Não abrir segunda árvore de build (~9–13 GB) sem autorização.
7. Reportar com saída real de comando. Hipótese continua hipótese no relatório.

## 2. Painel (verificado hoje)

| Medida | Valor |
|---|---|
| Código do port (`ports/zeebo/*.c,*.h`) | 10.872 linhas; maiores: `zstrip.c` 1.681, `zaudio.c` 1.483, `zlive.c` 1.122, `zmix.c` 761, `zshinobi.c` 687 |
| Marcadores `TODO/FIXME` no port | 7 (4 arquivos): `kmRenderTexture`, `kmSetUserClipping` (stubs de `zkamui.c`), `ufAutoSynch`, `pad_jump_buttons_signed` (`zshinobi.c`), 1 comentário em `zlive.c` |
| Testes próprios do port | 167 linhas (`ports/zeebo/tests/`: `boom_test.c`, `vmu_build_test.py` + referências); os gates reais são de integração (hash de quadros, selftest) |
| CI (`.github/workflows/check.yml`) | roda `make test/check/lint` do decomp; **não roda nada de `ports/zeebo`** (precisa de disco, zeebx e toolchain) |
| `build/zeebo` | 13 GB; `game/ovlcache` 8,5 GB com **85.385 arquivos de nome-hash** (não são `.ovl`: há 498 `.ovl` em todo `build/zeebo`; o "~22.000 cópias" do `todo.md` não é comparável e não sei se cresceu) |
| Disco `/` | 467 GB, 97% usado, 14 GB livres |
| `.mod` embutindo `/home/rafaelfrequiao/...` | 10 strings no build de 25/11 [DOS DOCS]; **nenhum `-ffile-prefix-map` no `Makefile`/`game.mk`** [LIDO hoje] |
| Scripts com `$HOME/projects/...` fixo | 7 arquivos; dois binários zeebx diferentes por script (ver T2) |

## 3. Itens, em ordem de prioridade

Legenda de camada: **A** = o agente faz sozinho (sem build pesado, sem ação destrutiva);
**B** = precisa de decisão/autorização do Rafael antes ou durante; **C** = trabalho de engenharia maior (build + gates + teste no zeebx).

| ID | Item | Camada | Gravidade | Origem |
|---|---|---|---|---|
| T1 | `hash_ref.sh` não confere se o `.mod` é `DEBUG_TITLE=0` | A | alta (já gerou um falso "vermelho") | `todo.md`; grep de `DEBUG_TITLE` em `hash_ref.sh` = 0 hoje |
| T2 | Caminhos e binário do zeebx espalhados pelos scripts | A | média | 7 scripts, ver §4 |
| T3 | Docs do port com os dados do dump de hardware (rodada 4) e contagem errada de extensões | A | média | ver §4 |
| T4 | `todo.md` desatualizado (itens já fechados por commit) | A | baixa | `944d663`, `dbea045` |
| T5 | `.mod` embute caminho do usuário (D14) | B | alta antes de distribuir | `Makefile`, `game.mk` sem prefix-map |
| T6 | Disco/cache: `ovlcache` 85 mil arquivos, `/` a 97% | B | alta (risco de build parar) | `du`/`find` hoje |
| T7 | Cron do roadmap pausado e com `git add -A ports/zeebo/docs` | B | média | `todo.md` (id `9f2e68aa0549`) |
| T8 | CI não cobre o port | B | média | `check.yml` |
| T9 | Pacote alpha (tamanho, defeito GLES11 nos 7z atuais, LEIA-ME) | B | alta para tester com Zeebo real | `todo.md` |
| T10 | Mipmaps ausentes (D1) | C | alta (visual) | D1; `zstrip.c`/`ztexture.c` sem mips |
| T11 | Sprites 3D por cima da geometria + contorno preto (D2/D3) | C | média | D2, D13 |
| T12 | `robo_search`: 2 faults determinísticos (linhas 26 e 68 do menu de debug) | C | média | `src/enemy/robo.c:1929` |
| T13 | Textura errada em sprites 2D com texlist curto (painel de pause) | C | média | W5/W6 do roadmap |
| T14 | Som: SFX 259 ausente, 17/179 clipes, pitch bend (DD15) | C | média | `todo.md` |
| T15 | Pacing (31,78 ms vs 33,33) e `MENUFPS30` sem medida no aparelho | C | baixa/média | `todo.md`, não reconferido |
| T16 | Stubs que o jogo ainda pode pedir: `kmRenderTexture`, `kmSetUserClipping` | C | baixa | `zkamui.c:29,62` |
| T18 | Resíduos menores dos relatórios de 25/11 (lista abaixo) | C | baixa | D4, D5, D6, D10, D12; `todo.md` |
| T17 | Arquivos grandes sem teste unitário (`zstrip`, `zlive`, `zaudio`) | C | média | contagem hoje |
| T19 | Crash ao falar com NPCs/Tikal em Mystic Ruins (`adv02`) e Past (`adv03`) + corrupção Shift-JIS em `zgdfs_relocate` | C | **crítica** (crash 100% determinístico em qualquer idioma) | `zrebase.c:29`, `zgdfs.c:520`, `slot-2.zbxstate` (02/12) |
| T20 | Gargalo de CPU em colisão global (`asm.o` `f__*` + `polygon_sweep`) e multiplicadores de Emerald Coast (`stg01`) | C | **alta** (`867` quedas 3-VSync em `stg01` `1-1`) | `Sonic Adventure 1 (Zeebo eNAND).log`, `slot-4.zbxstate`, `sa1g.elf` (02/12) |
| T21 | Crash ao acionar o atalho de debug `L+R+Cima` (3 s) durante partida ativa (`zgame_reset` não limpa `.bss`/tasks/`contexts[]`) | C | **alta** (`invalid access to 0x00000006` ao trocar de fase) | `zsys.c:210-214`, `zthreads.c:359-368,442-453` (02/12) |
| T22 | Opcional de localização: vozes em inglês (`voice=jp\|en`, ~42,5 MiB) e texturas ocidentais de menu (`sa1_tex_en.pak`, ~8 MiB) a partir do disco USA | B/C | baixa/média (menus principais são textura e seguem em JP) | `handoff-2026-12-02.md`, `sa1_tips.txt` (02/12) |
| T23 | Ajuste fino de localização apenas nos modos EN/ES (resumo do E-102 deslocado 1 slot no disco USA + 1 entrada em branco em `en.ztx`) | C | baixa (PT-BR já está 100% alinhado e provado em tela) | `gen_ptbr.py`, `en.ztx`, `es.ztx` (02/12) |
| T24 | Auditoria e conversão dos **45 pontos de entrada SH-4 emulados** restantes em `asm.o` (`f__*`) para ASM ARM1136EJ-S super-otimizado (ARMv6/DSP) | C | **alta** (elimina emulação de banco SH-4 e soft-float `libgcc` nos laços quentes) | `sa1g.elf` (`0x0004f8dc..0x00052fbc`), `zfpu.c` (02/12) |
| T25 | Auditoria e LOD lógico das IAs secundárias que roubam CPU (IA do Tails em `npc.c` = `54.098 ms` self, mais `race.c`, `rival*.c`, `animal.c`, badniks) | C | **alta** (`tails_step` custa mais que o próprio `sonic_step` em `stg01`/`stg04`) | `Sonic Adventure 1 (Zeebo eNAND).log`, `src/player/npc.c` (02/12) |
| T26 | Sub-menu `EFEITOS DE FASE & CPU` no `zmenu` (`L+R+Baixo`, `menu_page=1`) com 8 toggles ao vivo (`footprints`, `partner_ai`, `flora_fauna`, `weather`, `crowds`, `mirrors_water`, `shadows`, `fx_glare`) mapeados nos 41 módulos | C | **média/alta** (corta `footprints_run` `13.797 ms` self, `beach_bkusa` `7.697 ms`, `tails_step`, espelhos, multidões e chuva/neve) | `docs/submenu-features-fases-zmenu-2026-12-02.md` (02/12) |

## 4. Fichas das tarefas da camada A (um agente pode pegar já)

### T1 — `hash_ref.sh` recusar build que não seja `DEBUG_TITLE=0`
- Problema: o script compara hash de quadros mas não constrói nem confere o `.mod`. Em 25/11 o cron declarou "vermelho" com
  outro build; com `DEBUG_TITLE=0` deu IGUAL (`AUDIO=0` `d16c924b`; `AUDIO=1` `e383bc74`).
- Fazer: detectar como o build registra os flags (há "carimbo de flags", commit `47d0bc5`; ver `tools/build.sh`, `game.mk:67-70`)
  e fazer `hash_ref.sh check` e `update` **abortarem com mensagem clara** se o `.mod` não for `DEBUG_TITLE=0`.
  Se o `.mod` não carregar a informação, gravar um carimbo no build e conferi-lo.
- Aceitação: (a) com o `.mod` atual de release, `hash_ref.sh check` roda como antes; (b) com um `.mod` marcado
  `DEBUG_TITLE=N`, aborta com exit ≠ 0 e mensagem; (c) mostrar a saída das duas execuções. Sem rebuild de 13 GB: se só houver um
  `.mod`, simular a segunda condição pelo carimbo, não compilando de novo.
- Proibido: regenerar `estado_hash.ref`; mudar o resultado do gate para o build bom.

### T2 — centralizar caminho do zeebx e `$HOME/projects`
- Medido: `check.sh`, `play.sh`, `tools/frame_hash.sh`, `tools/instr.sh` usam `.../zeebx-v060/...`; `tools/hash_ref.sh`,
  `tools/hash_gate.sh`, `tools/dd_matrix.sh` usam `.../zeebx-emu-copytex/...`. `dd_matrix.sh` e `instr.sh` também fixam o `.mod`.
- Fazer: um `tools/env.sh` (ou variáveis no topo de cada script) com `ZEEBX_V060` e `ZEEBX_COPYTEX`, mantendo **o mesmo padrão
  de cada script** (não trocar a versão do emulador de nenhum gate: isso mudaria hashes). Documentar no `ports/zeebo/README.md`
  qual script exige qual binário e por quê.
- Aceitação: `bash -n` em todos; `ZEEBX=... check.sh` e `hash_ref.sh check` se comportam como antes; `grep -rn '/home/' ports/zeebo/tools ports/zeebo/*.sh` = 0.

### T3 — docs com o dump de hardware, rodada 4
- Arquivar `~/Downloads/Telegram Desktop/extensions 4.txt` em `ports/zeebo/docs/` como
  `zeebo-gl-extensions-dump-4-hardwarelandia.txt`, com o mesmo cabeçalho de procedência dos outros (texto original, sem edição).
- Em `apis-graficas-zeebo-2026-11-25.md`: corrigir `GL_EXTENSIONS (25)` para **24** (a lista tem 24 nomes) e atualizar o §9:
  item 1 (MIRRORED_REPEAT: `glTexParameterx` em S e T deu `GL_NO_ERROR`; o render com `GL_LINEAR` em textura retangular segue não testado),
  item 3 (`GL_MAX_VERTEX_UNITS_OES` 4, depth 16 bits, stencil 0 bits — o Dev Guide trata o stencil de 4 bits como opcional, 0 provavelmente é a
  configuração do homebrew, não o limite do hardware), item 2 parcial (draw com filtro padrão e `GL_LINEAR` sem erro; falta a foto).
  `AEE_DEVICE_PLATFORM_ID` = 16000. Falta ainda `GL_MAX_LIGHTS`.
- Aceitação: nenhum número novo sem fonte no dump arquivado; não commitar (docs só com pedido).

### T4 — `todo.md`
- Reconciliar com o git: `zlive.c` já commitado (`dbea045`); "Sonic atrás dos botões" tem commit (`944d663`) — confirmar por state antes de riscar;
  HEAD citado no topo (`ec8feae`) está velho (hoje `0a805ea`). Não commitar o arquivo.

## 5. Camada B — o que depende do Rafael (o agente prepara, não executa)

- **T5 (D14).** Proposta pronta: `-ffile-prefix-map=$(CURDIR)=.` nos `CFLAGS` de `Makefile` e `game.mk`, mais o prefixo do `zeebo_demoscene`.
  Custo: muda o SHA, pede rebuild, todos os gates, retestes (menu de debug, VMU, MENUFPS30) e recompactar os dois 7z com nome novo.
  Conferir depois com `strings -a` por `/home/`, `/mnt/`, `/tmp/` (não verificado se há outros). Decisão pendente: fazer antes de qualquer
  distribuição fora do grupo interno.
- **T6.** O agente pode produzir **lista em dry-run** (sem apagar) do que é regenerável em `build/zeebo/game/ovlcache` (8,5 GB, 85.385
  arquivos) e `build/zeebo/game_o2` (1,2 GB), dizendo como regenerar e quanto custa. `build/zeebo/keep/` e `game_o2/` não entram sem autorização.
  Não investiguei o que gera tantos arquivos nem a taxa de crescimento.
- **T7.** O cron `sa1-zeebo roadmap 2h` (`9f2e68aa0549`) está pausado porque faz `git add -A ports/zeebo/docs`. Proposta: restringir o `git add` ao
  `roadmap-ate-o-titulo.md`. Config de cron é do Rafael; estado atual não reverificado hoje.
- **T8.** Opção barata para o CI: job com `shellcheck`/`bash -n` dos scripts de `ports/zeebo` e `python -m unittest` de `vmu_build_test.py`.
  Não dá para rodar o build do port no GitHub (sem disco do jogo nem zeebx). Decisão: vale ter um CI parcial?
- **T9.** Os dois 7z do alpha (completo e lite) levam o `.mod` `47d4c85c`, **com** o defeito do `glTexParameteri`/`glTexEnvi`, e o LEIA-ME não avisa.
  Nenhum tester com Zeebo real deve receber antes de um pacote novo (nome novo). Tamanho: nem o lite (1,07 GB) cabe com folga na eNAND de 1 GB; mínimo medido = grupo A, 431 MB.

## 6. Camada C — engenharia (cada uma é uma tarefa própria; usar as fichas dos relatórios de 25/11)

- **T10 mipmaps (D1).** Só o nível-base é decodificado e enviado. Hardware: Dev Guide 7.1.3, `SGIS_generate_mipmap` = Não; o dump real confirma
  que `OES_framebuffer_object` e `glGenerateMipmapOES` **não existem**, então mips têm de vir nível a nível por `glTexImage2D(level n)`.
  Arquivos: `assets/pvr.c`, `ztexture.c`, `zstrip.c`. Pede `hash_ref update` explicado e medir memória viva (`ttex`).
- **T11 D2/D3.** Causa provável da profundidade (lida no código em 25/11, não testada): `SCREEN_NEAR = -16` (`zstrip.c:38`, ortho em `:503` e `:967`) mais
  passe 2D sem depth test; o comentário de `zscene_game_frame` (`zstrip.c:1610-1613`) ainda descreve o ortho -1..1 (`(1 - z)/2`); o de `zstrip.c:35` está correto. Esboço: só strips de sprite 3D com ortho -1..1 e `GL_LEQUAL`. O contorno preto segue hipótese.
- **T12 `robo_search`.** Dois faults em `pc 0xba50c`, `player_work[0]` com lixo (`src/enemy/robo.c:1929`); hipótese não testada: `robo` roda antes de `player_init`. Falta A/B válido; documentar antes de corrigir. (As 70 outras linhas das 72 passam; D7 está fechado.)
- **T13, T14, T15, T16.** Ver `todo.md` e `roadmap-ate-o-titulo.md` (W5/W6; DD15; pacing; `kmRenderTexture` = reflexos). Dependem de state novo com o build atual e, em parte, do aparelho.
- **T17 testes.** `zstrip.c`, `zlive.c` e `zaudio.c` (4.286 linhas somadas) só têm gate de integração. Antes de refatorar qualquer um, escrever teste de
  caracterização (matriz de projeção/profundidade de `zlive.c`; empacotamento de strips de `zstrip.c`) rodável no host.

- **T18 resíduos (todos [DOS DOCS], não reverificados):**
  - D4: quadros apresentados 3.036 contra 3.088 (−1,7%) em 100 s; esperar o fix de pacing do zeebx da Esther e rodar `hash_ref.sh check`.
  - D5: Z-Pad "hold" nunca testado (suspeita: borda de `press` vista 2x com 2 passos por quadro).
  - D6: menu de debug só exercitado no título; falta testar dentro de uma fase e o reinício.
  - D10: candidatos de RAM (buffer de diálogo ~0,5 MB; 3 buffers de textura de 256 KB; 1 MB entre `MOTION` e `STREAM`), não medidos.
  - D12: classe BREW `0x0106e415` pedida e ausente no zeebx; origem não investigada. Halo do sol da Emerald Coast não conferido.
  - Eventos e filmes não exercitados no trace (grupo C, 630 MB, mantido por segurança); emendas dos tiles do chão no slot 4 sem referência do DC.
  - Lado zeebx (fora do repo): PR #139 sem revisão, hook `ZEEBX_LOAD_STATE` local, pico de 760 MB nunca explicado, teste que falha também no upstream, branches locais antigas.
  - `$TMPDIR` com ~4,9 GB (em 25/11) e `todo.md` pede autorização para limpar.
- **T19 Crash de NPC/Tikal em Mystic Ruins (`adv02`) e Past (`adv03`) + corrupção de texto em `zgdfs_relocate` [MEDIDO em 02/12/2026 + LIDO no código]:**
  - **Causa raiz 1 (deslocamento de `+0x2000`):** `ports/zeebo/zrebase.c:28-29` ancora `field_messages` globalmente em `zdc_ram + 0xbc000` (`ZDC(0x0cb48000)`), endereço válido apenas para Station Square (`config/adv00/symbols.txt:1487`). Já Mystic Ruins (`config/adv02/symbols.txt:882`) e Past (`config/adv03/symbols.txt:945`) linkam `field_messages` em `0x0cb4a000` (`+8.192 B`): todos os 7 `mr_mes_*.bin` e os 6 `past_mes_*.bin` trazem `table_ptr` em `0x0cb4a008..0x0cb4a470`. Na RAM de `slot-2.zbxstate` (`1a59691f…`), `mr_mes_s.bin` (`9.652 B`) subiu em `0x00f9adb4`, mas `zgdfs_relocate` converteu `table_ptr` (`0x0cb4a470`) por `ZDC()` para `0x00f9d224` (`+0x2470` em vez de `+0x0470`), fazendo `field_messages.table[0..11]` ler strings Shift-JIS e ponteiros `NULL`/fora de faixa antes mesmo de chegar ao `zloc_translate` (crasha em JP, PT-BR, EN e ES).
  - **Causa raiz 2 (varredura cega de palavras em `ports/zeebo/zgdfs.c:532-542`):** `zgdfs_relocate` trata qualquer `uint32` alinhado com topo `0x0c`/`0x8c` no intervalo `0x0c900000..0x0cffffff` como ponteiro, inclusive dentro do pool de strings Shift-JIS (`0x0c968e0a` aparece em `mr_mes_b/k/m/s.bin` e `ss_mes_s.bin`), adulterando o texto japonês original e quebrando o hash FNV-1a.
  - **Correção prevista:** relocar apenas os campos estruturais de `struct field_messages` (`table` → `script_row[i].script` / `runs` → arrays de ponteiros até `NULL`/`-2`) subtraindo a base DC inferida de `w[1] & 0xffffe000u` (`0x0cb48000` vs `0x0cb4a000`) relativa ao endereço `buf` efetivamente lido; validar com teste host sobre todos os 20 `*_mes_*.bin`.
- **T20 Gargalo de CPU em colisão global (`asm.o` + `polygon_sweep`) e em Emerald Coast `stg01` [MEDIDO em 02/12/2026 + LIDO no código]:**
  - **Evidência medida (`Sonic Adventure 1 (Zeebo eNAND).log`, `689,3 s`, `20.592` quadros + `slot-4.zbxstate` em `stg01` `1-1` com `26` malhas / `2.770` polígonos ativos / `near_count = 40`):** `Emerald Coast 1-1` caiu para `28,0 FPS` médio com `867` quedas de 3 VSyncs (`Step = 14,7 ms`, picos `cpu_step = 2.197 ms / 4s`). Top Self CPU global de tasks: #1 `sonic_step` (`54.993 ms`, `1,664 ms/call`), #2 `tails_step` (`54.098 ms`, `1,735 ms/call`), #3 `camera_restore` (`15.350 ms`), #4 `stg01:footprints_run` (`13.797 ms` self / `23.253 ms` incl).
  - **Causa 1 (`16` rotinas de colisão/vetores ainda emulando SH-4 em `asm.o`):** inspeção de `build/zeebo/sa1g.elf` mostrou que `polygon_find_floor` (`0x0004ff1c` → `f__polygon_find_floor`, `1.768 B`) e `polygon_find_heights` (`0x0004ff70` → `f__polygon_find_heights`, `1.932 B`) continuam nos wrappers `W` gerados pelo `asm2c.py` (copiando registradores SH-4 simulados em RAM), apesar de `engine/dc/mesh.c:423-508` já implementar ambos em C limpo; o mesmo ocorre com `matrix_calc_point`, `mesh_point_distance2_across`, `point_distance*`, `vector_unit*`, `vector_magnitude*`, `vector_inner_product*`, `vector_dot_from` e `angle_arc_tan2`.
  - **Causa 2 (`polygon_sweep` em `src/collision/polygon.c:3593-3861`, 16 call sites):** para cada triângulo de `mesh->near`, calcula `njScalor` + `njUnitVector` (duas normalizações seguidas), chama `acosf(normal.y)` e `atan2f(normal.x, normal.z)` da `libm` em soft-float (`~600–1.000` instruções ARM), monta duas rotações 4×4 (`njRotateX`/`Y`) e faz `4× njCalcPoint` **antes** de testar a distância escalar ao plano (`njAbs(at.y) <= ball->radius` na linha `3750`). Um pré-rejeito escalar `|dot(pos - v0, unit_normal)| > radius + length` (e base ortonormal direta sem `acosf`/`atan2f`/`njRotate`) corta ~85–95% dos triângulos sem tocar em `libm`.
  - **Causa 3 (multiplicadores de `stg01`):** IA do Tails duplicando todo o pipeline de colisão em `1-0`/`1-1`, `footprints_run` (`modules/stg01/footprints.c`) sondando terreno todo passo para dois personagens, `world_model_step` (`src/object/common.c:850`, `326.271` chamadas / `7.745 ms` incl) e tasks de `1-1` (`amenbo_step` `2,300 ms/call`, `animal_start` `1,086 ms/call`, `beach_bkusa_step` `110.388` chamadas).
- **T21 Crash no reset `L+R+Cima` (menu de fases de debug) durante partida ativa [MEDIDO + LIDO no código em 02/12/2026]:**
  - **Sintoma medido:** acionar `L+R+Cima` por 3 s (`zdebug_menu_watch` em `ports/zeebo/zsys.c:210-214`) no meio de uma fase (ex.: Speed Highway → menu de debug → Emerald Coast) derruba o jogo com `invalid access to 0x00000006` (`task_create` devolvendo `NULL` em `beach_act_start`, que escreve através do ponteiro nulo).
  - **Causa raiz (`ports/zeebo/zthreads.c:359-368` e `442-453`):** `zgame_reset()` seta `reset_wanted = 1`, mas o tratamento em `zgame_step()` chama apenas `zchain_reset()`, `zstrip_tex_release_all()` e recria `game_sp = make(game_stack, GAME_STACK, game_main)` — **sem** limpar a tabela de corrotinas secundárias `contexts[0..31]`, **sem** encerrar streams/vozes ativos em `zaudio.c` e **sem** zerar ponteiros `struct task *` estáticos em `.bss` deixados pela fase interrompida. Quando a nova fase reinicializa `task_pool` nos mesmos endereços determinísticos, ponteiros/corrotinas órfãos da fase anterior corrompem `task_free_list`.
  - **Correção prevista (aguarda autorização do Rafael):** no bloco `if (reset_wanted)` de `zthreads.c`, chamar `task_destroy_all()`/`task_init()` (ou zerar o intervalo seguro de `.bss` do jogo preservando estado do port/config), zerar `contexts[]` em `zthreads.c` e parar canais ativos em `zaudio`; validar trocando fases repetidas vezes (`stg04` → `L+R+Cima` → `stg01` → `L+R+Cima` → `adv02`) com `0` faults.
- **T22 Opcional de localização — Vozes em inglês (`voice=jp|en`) e texturas ocidentais de menu (`sa1_tex_en.pak`) [PLANEJADO em 02/12/2026]:**
  - **Contexto:** o `zloc.c` traduz texto renderizado via `bitmap_print`, mas os menus principais (título, seleção de cartão VMU, seleção de arquivo, roda de personagens e opções) são texturas PVR/PVM japonesas, e o áudio de falas está em japonês.
  - **Escopo previsto (depende de decisão/autorização do Rafael):** ferramenta offline (`extract_en_assets.py`) lendo o disco local USA Rev A sem versionar bytes de ROM no git para gerar: (a) `event_adx_en.zva` (`2.088` slots alinhados ao decomp JP, ~39 MiB em `16 kHz` IMA ADPCM), (b) `17` bancos `*_E.MLT` de vozes de gameplay via `sfx_render` (~3,5 MiB, total ~42,5 MiB de vozes), e (c) container opcional `sa1_tex_en.pak` (~8 MiB com `27` `*_E.PRS` compatíveis + `6` `*_E.PRS` reindexados para o layout JP + `79` `*_E.PVR`), controlado ao vivo por chave `voice=jp|en` (e/ou `lang!=jp`) em `udata/gfx.cfg` + `zgdfs.c`/`zaudio.c` (cabendo ambos os idiomas em ~470 MiB na eNAND de 1 GB).
- **T23 Ajuste fino de localização nos modos EN e ES (`en.ztx` / `es.ztx`) [MEDIDO em 02/12/2026]:**
  - **Contexto:** o modo PT-BR (`ptbr.ztx`, `3.030` entradas / `156.596 B`) já está 100% alinhado por página via `ports/zeebo/tools/summary_pt.json` (`518` entradas) e comprovado visualmente em tela (`GAME_MODE_SUMMARY`). Nos modos Inglês (`en.ztx`, `3.021` entradas) e Espanhol (`es.ztx`, `3.020` entradas) restam duas sobras vindas diretamente do disco USA:
    1. **Resumo de E-102 deslocado 1 slot no disco USA:** chaves como `0x125b4c080e305033` (`引キ続キ Ｅシリーズノ 捜索ヲ 進メル。`), `0x6fbbe28cf5bcb895` (`マスターノ メイレイハ 絶対ダ。`) e `0x9cdbda163b20c403` (`理解不能。任務ニ 戻ル。`) recebem no disco USA o parágrafo do slot vizinho em EN e ES.
    2. **1 entrada em branco em `en.ztx`:** hash `0x66224e9ed05692b9` (`くれるのかな？`, último slot de uma página em que o EN oficial coube nas linhas anteriores e gravou `' '`).
  - **Correção prevista:** aplicar realinhamento/reflow por página equivalente ao `summary_pt.json` para os ramos `en` e `es` do `SUMMARY.PRS` em `ports/zeebo/tools/gen_ptbr.py` e tratar slots finais vazios sem perder o marcador `\t`/`\a`.
- **T24 Auditoria e substituição da emulação SH-4 (`asm.o` / `asm2c.py`) por ASM ARM1136EJ-S super-otimizado [MEDIDO no `sa1g.elf` em 02/12/2026]:**
  - **Inventário completo medido em `build/zeebo/sa1g.elf`:** dos `94` wrappers `W` gerados por `asm2c.py` em `asm.o` (`0x00037000..0x00053000`), `ports/zeebo/zfpu.c` sobrescreveu `49`, mas **`45` pontos de entrada continuam saltando em `f__*`** (copiando registradores SH-4 simulados `r0..r15`, `fr0..fr15`, `xf0..xf15` na RAM):
    1. **Colisão e malha (`src/collision/mesh.src` — 3):** `polygon_find_floor`, `polygon_find_heights`, `mesh_point_distance2_across`.
    2. **Vetores, distâncias, matrizes e interpolação (`src/system/vector.src`, `math.src`, `src/draw/model.src` — 17):** `vector_inner_product`, `vector_inner_product_across`, `vector_magnitude`, `vector_magnitude_across`, `vector_unit`, `vector_unit_across`, `vector_dot_from`, `point_distance`, `point_distance_across`, `point_distance_squared`, `point_distance_squared_across`, `angle_arc_tan2`, `matrix_calc_point`, `matrix_load_parent`, `point_project_centered`, `weighted_sum`, `weighted_sum_angles`.
    3. **Projeção/view/câmera/luzes/cores Ninja (`sdk/ninja/*.src`, `src/draw/palette.src` — 25):** `njProjectScreen`, `njClearMatrix`, `njInitMatrix`, `njMirror`, `njRotateViewXAbsolute`, `njRotateViewXRelative`, `njRotateViewYRelative`, `njRotateViewZAbsolute`, `njTranslateViewAbsolute`, `njTranslateViewRelative`, `njInitView`, `njSetPerspective`, `njClipZ`, `njRollCameraInterest`, `njRoundOff`, `create_light`, `njSetLightAngle`, `njSetLightRange`, `color_to_argb`, `color_from_argb`, `color_multiply`, `color_from_argb_unit`, `palette_mix`, mais `njCalcPoint_asm` e `native_jsr`.
  - **Próximo passo de engenharia (documentar ranking por ciclos + implementar ASM ARM11):** perfilar frequência/ciclos de cada uma das `45` `f__*` e também das rotinas já em C de `zfpu.c` (`sa_ftrv` / `njCalcPoint` / `njCalcVector` / `njPushMatrix` / `zmath_rsqrtf_fast`) para reescrever os núcleos mais quentes em **ASM ARM1136EJ-S (ARMv6 + multiplicador DSP de 1 ciclo: `SMULL`/`SMLAL` 64-bit, `SMMUL`/`SMMLA`, `CLZ`, barrel shifter)** evitando chamadas `__aeabi_fmul`/`__aeabi_fadd` da `libgcc`, com gate `novfp.sh` (`0` instruções VFP) + paridade numérica no `host-selftest` + `hash_ref: IGUAL`.
- **T25 Auditoria e escalonamento (LOD de lógica) das IAs secundárias que roubam ciclos de CPU [MEDIDO no log de 689,3 s + LIDO no código em 02/12/2026]:**
  - **Evidência principal — IA do Tails acompanhante (`src/player/npc.c` + `src/player/tails.c`):** ao jogar com Sonic, `npc.c` instancia o Tails completo em `player_work[1]` dirigido por `npc_steer` (`NPC_FOLLOW`: `STEER_RUN`, `STEER_JUMP`, `STEER_FLY`, `STEER_DESCEND`, `STEER_CATCH_UP`, e `NPC_WAIT`/`NPC_HIDDEN` a `y = 1.000.000`). No log real `Sonic Adventure 1 (Zeebo eNAND).log` (`20.592` quadros), `tails_step` consumiu **`54.098 ms` self** (`31.186` chamadas, **`1,735 ms/call` — superando o próprio `sonic_step` com `1,664 ms/call`!**), além de dobrar `world_collect_near_players` (varre todas as landtables/objetos para P0 **e** P1) e `stg01:footprints_run` (`13.797 ms` self), mesmo quando o Tails está fora da câmera (`unseen > 0`), voando alto ou oculto.
  - **Demais IAs da mesma classe mapeadas no código para auditar e medir:**
    1. **Corridas da campanha do Tails (`src/player/race.c`):** roda Sonic (`player_work[1]`) ou Eggman completos com física integral de 2 personagens em Windy Valley 3, Speed Highway 1, Sky Deck 1, Ice Cap 3 e Casinopolis 2.
    2. **Batalhas de rivais (`src/player/rival.c`, `rival_knuckles.c`, `rival_e102.c`):** rodam Sonic, Knuckles ou E-102 completos em `player_work[1]`.
    3. **IAs específicas de campanha:** perseguidor Zero na campanha da Amy (`modules/b_robo/` e fases Action), pássaro da Amy (`src/player/amy_bird.c`), peixes/Froggy na pesca do Big (`src/player/fish.c`, `fishing.c`) e Chao (`src/chao/`).
    4. **Entidades/badniks ambientais com sondagem de terreno a 60 Hz:** `animal_step` (`src/object/animal.c`, `3.708 ms` self / `1,086 ms/call`), `amenbo_step` (`src/enemy/amenbo.c`, `2.801 ms` self / `2,300 ms/call`), `saru`, `kani`, `unidus`, `spinna`.
  - **Plano de ação (sempre sob `!demo_playing` para preservar `hash_ref`):** (a) suprimir física/colisão de `player_work[1]` quando `npc.c` estiver em `NPC_WAIT`/`NPC_HIDDEN`/`NPC_GONE`; (b) quando o Tails NPC estiver fora de câmera (`unseen > N`) ou em voo sem controle humano na porta B (`mode != NPC_PAD`), usar cinemática leve / colisão de malha decimada (1× por quadro e sem `footprints_run` fora de vista); (c) aplicar decimação de `ground_below`/`polygon_find_heights` por distância à câmera em `animal_step` e badniks distantes.
- **T26 Sub-menu `EFEITOS DE FASE & CPU` no `zmenu` (`L+R+Baixo` / `*`) com toggles ao vivo por categoria de efeito (`udata/gfx.cfg`) [AUDITADO nos 41 módulos em 02/12/2026]:**
  - **Documento completo:** `ports/zeebo/docs/submenu-features-fases-zmenu-2026-12-02.md`.
  - **Restrição de UI verificada (`ports/zeebo/zhud.c:2149-2205`):** a página atual do `zmenu` já usa `22` linhas × `17 px` = `374 px` de `413 px` úteis em `640×480` — cabe exatamente 1 linha `EFEITOS DE FASE / CPU -> ABRIR SUB-MENU` (ou troca de aba com `L`/`R`) levando a `menu_page = 1`.
  - **8 toggles mapeados com segurança de gameplay:** `footprints` (`stg01/footprints.c` `13.797 ms` self, `stg08/snow_trail.c`, `sboard/sand*.c`), `partner_ai` (`src/player/npc.c` `tails_step` `54.098 ms` self), `flora_fauna` (`stg01/plants.c` `7.697 ms` incl, gaivotas, cardume `school.c`, borboletas, águias, morcegos, aranhas, moscas `stg09/flies.c`, águas-vivas `stg12/jellyfish.c`, `amy_bird.c`), `weather` (`b_chaos0/rain.c`, `stg08/snowfall.c`, folhas de `stg02/wind.c` e `adv02/windy.c`, gotas/spray de `stg09`, puffs de fumaça de `stg05`/`stg10`/`stg12`/`adv03`, `shooting/streaks.c`, confetes de `al_race`), `crowds` (apenas os caminhantes de rota `crowd_route_create`/`walker_step` dentro de `adv00/adv02/adv03/crowd.c` + `adv00/traffic.c` preservando `FLAG_TRAFFIC`, **mantendo intactos** `*_messages_load`/`script_set_lines_table`, cidadãos fixos de dica `crowd_person_init` `work->row < field_messages.people`, `people.c` e `stg04/traffic.c`), `mirrors_water` (`stg03/mirror.c` reflexos duplos + ondas por vértice em `stg01/sea.c` e `b_chaos4/swamp.c`, preservando o puzzle `stg07/mirror.c`), `shadows` (suprimindo apenas o desenho em `shadow_draw_placed`/`ring.c:267`/`adv*/shadow.c` sem alterar o retorno `Float ground` de `shadow_draw()` usado por `e102.c` e inimigos!) e `fx_glare` (`lens.c`/`flare.c`/`glare.c`, `adv0130/hall_lights.c`, poeira/faíscas decorativas). Todos forçam padrão DC quando `demo_playing != 0`.

## 7. O que este relatório NÃO verificou

- Nenhum build, `make check` ou gate foi rodado; os números de gates (752/752 etc.) são dos docs.
- Estado do cron, dos PRs do zeebx (#139) e das branches do zeebx: lido do `todo.md`, não conferido.
- Os 10 caminhos `/home/` no `.mod`: do relatório D14; hoje só confirmei que o `Makefile`/`game.mk` não têm prefix-map.
- `zeebx-v060` vs `zeebx-emu-copytex`: confirmei só os caminhos nos scripts, não qual deles existe/está atual.
- Leituras visuais citadas (D2/D3/D13) foram feitas por modelo de visão sem referência do Dreamcast: indícios.

## 8. Ordem sugerida

T1 → T2 → T3/T4 (agente, camada A, horas) · decisões do Rafael: T6, T5, T9, T7, T8 · depois T12 (bug determinístico, escopo pequeno) → T10 (maior ganho visual) → T11 → T13–T17.
