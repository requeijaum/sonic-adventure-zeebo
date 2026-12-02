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

## 7. O que este relatório NÃO verificou

- Nenhum build, `make check` ou gate foi rodado; os números de gates (752/752 etc.) são dos docs.
- Estado do cron, dos PRs do zeebx (#139) e das branches do zeebx: lido do `todo.md`, não conferido.
- Os 10 caminhos `/home/` no `.mod`: do relatório D14; hoje só confirmei que o `Makefile`/`game.mk` não têm prefix-map.
- `zeebx-v060` vs `zeebx-emu-copytex`: confirmei só os caminhos nos scripts, não qual deles existe/está atual.
- Leituras visuais citadas (D2/D3/D13) foram feitas por modelo de visão sem referência do Dreamcast: indícios.

## 8. Ordem sugerida

T1 → T2 → T3/T4 (agente, camada A, horas) · decisões do Rafael: T6, T5, T9, T7, T8 · depois T12 (bug determinístico, escopo pequeno) → T10 (maior ganho visual) → T11 → T13–T17.
