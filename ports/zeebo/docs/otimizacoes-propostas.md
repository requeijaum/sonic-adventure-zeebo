# Otimizacoes propostas para o port (2026-11-24)

> **Nota de data (04/12/2026):** documento de 24/11/2026. Números, hashes, "pendente" e "não implementado" valem para aquela data e podem ter sido superados. O estado atual está em `zeebo-port-roadmap.md` (seção "Estado operacional" e seção 7); a sincronia com o upstream em `upstream-sync.md`.

Base de medicao: **Chaos 0** (`DEBUG_TITLE=35`), 80 s de zeebx, **2443 quadros
apresentados**, 23,1 bi de instrucoes. Perfil por amostragem de PC (652 mil amostras) e
histograma de chamadas do guest. Nada aqui esta implementado; cada item diz como provar o
ganho.

## Onde o tempo vai hoje

Perfil (Chaos 0, build de 24/11 a noite):

```
soft-float            63,7% das amostras
sa_ftrv                7,7%   FTRV generico (multiplicacao de matriz)
sprite_view            7,3%   4 cantos de sprite (expansao direta, ja sem FTRV)
f__njInvertMatrix      5,4%   inversa de matriz nos welds
draw_meshset_gl        3,8%
sqrtf                  3,8%
polygon_find_heights   3,7%   colisao
njCalcPoint            3,7%
shz_xmtrx_ftrv_        3,5%
njRotateXYZ            3,1%
njCalcVector           3,1%
surface_upload         3,1%   (so carregamento)
zstrip_model_vertex    3,0%
mesh_edge_side         2,2%   colisao
world_list_near        2,2%   colisao
sa_fipr                2,0%
njRotateX/Y            3,4%
polygon_sweep          1,7%   colisao
```

Chamadas de API do guest por quadro (2443 quadros):

```
DrawArrays        486   (221 do zstrip, ~265 do zlive)
BindTexture       337
LoadMatrixx       397
MatrixMode        154
DepthMask          65
Enable/Disable     55/53
LoadIdentity       10
aee_GetUpTimeMS   396
texturas vivas no stage: 520
```

## A. Chamadas de driver (o que domina no console, invisivel no zeebx)

O zeebx rasteriza na CPU do PC: o custo de uma chamada GL aparece como trabalho no host,
nao como instrucao do guest. Estes itens nao rendem instrucoes no zeebx; rendem no
Adreno 130 (driver + binning). Medem-se pela **contagem de chamadas**, que e deterministica.

### A1. Agrupar strips opacos por textura

- **Evidencia:** 337 `BindTexture` por quadro com 520 texturas vivas. O guia (secao de
  texturas) documenta um **cache de 8 KB**, cujo encaixe otimo e 64x64x16bpp / 32x128:
  quase nenhuma textura nossa cabe, entao cada troca e um miss garantido.
- **Acao:** na flush, ordenar os strips opacos por `texId` (estavel dentro do grupo, para
  nao mexer na ordem relativa). Translucidos ja sao ordenados por z e nao entram.
- **Ganho esperado:** binds de 337/quadro para a ordem do numero de texturas ativas.
- **Risco:** ordem de opacos com Z-buffer 16 bits nao muda a imagem, exceto z-fighting.
- **Como medir:** contagem de `BindTexture` no histograma; instrucoes; e diff de imagem
  (md5 do BMP final + mean abs diff de 30 quadros) para provar que nada mudou de cor.
- **Esforco:** pequeno (o radix do zstrip ja existe; e outra chave).

### A2. Juntar strips contiguos num `DrawArrays`

- **Evidencia:** 486 draws por quadro, 221 deles do zstrip; cada meshset pequeno vira uma
  chamada.
- **Acao:** concatenar strips vizinhos com o mesmo estado (textura, blend, depth mask) num
  unico array antes de submeter.
- **Ganho esperado:** centenas de draws por quadro viram dezenas.
- **Risco:** medio (mexer na montagem dos arrays e nos contadores de estado).
- **Como medir:** contagem de `DrawArrays`; diff de imagem; `hash_ref` (vai mudar de
  alinhamento, entao comparar as marcas iniciais).

### A3. Cache da matriz de modelo (LoadMatrixx)

- **Evidencia:** 397 `LoadMatrixx` por quadro. A projecao ja tem cache
  (`proj_differs()`); a modelview nao. Efeitos, particulas e sprites repetem a mesma
  matriz do objeto anterior.
- **Acao:** guardar os 16 valores da ultima modelview carregada e pular o `LoadMatrixx`
  quando forem iguais.
- **Risco:** baixo. **Medir:** contagem de `LoadMatrixx`.

### A4. Reduzir trocas de estado por ordenacao

- **Evidencia:** 65 `DepthMask`, 55 `Enable`, 53 `Disable` por quadro, com shadow ja
  funcionando (`gl_dmask`, `gl_blend`, `gl_tex2d`): o numero e de trocas reais, causadas
  pela alternancia opaco/translucido.
- **Acao:** desenhar todos os opacos antes dos translucidos (e os deferidos do zlive ja
  estao em lote); revisar se o zlive submete intercalado.
- **Risco:** baixo. **Medir:** contagem das tres chamadas.

## B. CPU do jogo (o que o zeebx mede)

### B1. Inversa de matriz nos welds (`f__njInvertMatrix`, 5,4%)

- **Evidencia:** 126 chamadas de `njInvertMatrix` partem de `path_editor_reorder`, 62 de
  `event_motion_weld`, 62 de `event_motion_weld_pose`, 32 de `event_weld`.
- **Acao:** cachear a inversa por matriz de origem (comparar 12 floats) ou explorar que
  weld rigido so precisa da transposta da rotacao.
- **Ganho esperado:** ate ~4% das instrucoes. **Risco:** baixo com cache por comparacao.

### B2. Multiplicacao de matriz (`sa_ftrv` 7,7% + `shz_xmtrx_ftrv_` 3,5%)

- **Evidencia:** o maior bloco restante depois do `sprite_view`. Sobrou de `njGetMatrix` ->
  `shz_xmtrx_mul4x4_colsf_` e das pilhas de matriz (`njPushMatrix`/`njScale`/
  `njRotateXYZ`).
- **Acao:** eliminar multiplicacoes de identidade (se a matriz empilhada e identidade, o
  `mul4x4` e copia) e nao recalcular `njDetMatrix` quando a matriz nao mudou.
- **Risco:** baixo se cada atalho for provado no host (como foi o `zam_turn`).

### B3. Colisao (`polygon_find_heights`, `mesh_edge_side`, `world_list_near`,
`polygon_sweep` = ~10% em Chaos 0; **~68%+ do Step em fases abertas como Emerald Coast**)

- **Evidencia original (Chaos 0, 24/11):** ja documentado no roadmap: um laco de soft-float por
  entrada, sem laco redundante; o custo esta no numero de chamadas por quadro.
- **Evidencia nova medida em jogo real (02/12/2026 — `Sonic Adventure 1 (Zeebo eNAND).log`,
  `689,3 s`, `20.592` quadros + `slot-4.zbxstate` em `Emerald Coast 1-1` + `sa1g.elf`):**
  - Em `Emerald Coast 1-1` (`26` malhas vivas, `2.770` poligonos no pool, `near_count = 40`), o
    FPS cai para `28,0` com **`867` quedas para 20 FPS (3 VSyncs)** e `Step = 14,7 ms` (`sonic_step`
    `54.993 ms` self + `tails_step` `54.098 ms` self + `camera_restore` `15.350 ms` +
    `stg01:footprints_run` `13.797 ms` self).
  - **Achado 1 (`asm.o` SH-4 ainda ativo na colisao):** 16 rotinas de colisao/vetores em
    `sa1g.elf` (`0x0004f8dc..0x000500ac`) ainda caem nos wrappers `W` do `asm2c.py` com banco de
    registradores SH-4 simulado em RAM: `polygon_find_floor` (`f__polygon_find_floor`, `1.768 B`),
    `polygon_find_heights` (`f__polygon_find_heights`, `1.932 B` — embora `engine/dc/mesh.c:423-508`
    ja tenha a versao C limpa!), `matrix_calc_point`, `mesh_point_distance2_across`,
    `point_distance*`, `vector_unit*`, `vector_magnitude*`, `vector_inner_product*`,
    `vector_dot_from` e `angle_arc_tan2`.
  - **Achado 2 (`polygon_sweep` em `src/collision/polygon.c:3593-3861`):** para cada triangulo
    candidato em `mesh->near`, calcula `UNIT_NORMAL` com `njScalor` + `njUnitVector` (duas raizes),
    chama `acosf` e `atan2f` da `libm` em soft-float (`~600–1.000` instrucoes ARM), faz
    `njPushMatrix` + `njRotateX` + `njRotateY` + `4x njCalcPoint` e **so na linha `3750`** testa
    `njAbs(at.y) <= ball->radius`.
- **Acao em 3 camadas:**
  1. Promover em `zfpu.c`/`mesh.c` as 16 rotinas `W` restantes de colisao/vetores para C nativo
     ARM (usando `zmath_rsqrtf_fast` e `atan2` inteiro/LUT onde seguro, validando contra `asm.o`
     no `host-selftest`).
  2. Em `polygon_sweep`, rejeitar triangulos pelo produto escalar `|dot(pos - v0, n_unit)| >
     ball->radius + length` **antes** de `acosf`/`atan2f`/`njRotate` (descarta ~85–95% dos
     triangulos em ~10 operacoes float) e unificar `UNIT_NORMAL` numa unica `rsqrt`.
  3. Em fases com IA acompanhante (`stg01`), reduzir frequencia de sondagem de `footprints_run` /
     colisao secundaria da IA do Tails quando fora de vista ou distante, preservando `demo_playing`
     e `hash_ref: IGUAL`.
- **Risco:** medio (mexer em colisao pode alterar fisica/demos; exige `hash_ref: IGUAL` nas demos
  attract + teste de paridade contra `f__polygon_find_*` no host).

### B4. `sqrtf` 3,8%

- **Acao:** identificar os chamadores (histograma por endereco de retorno, como foi feito
  com `sa_ftrv`) antes de mexer. Se for normalizacao de vetor em colisao, o item B3
  resolve junto.

### B5. `aee_GetUpTimeMS` 396 por quadro

- **Evidencia:** o port so chama `GETUPTIMEMS` algumas vezes por tique; o volume vem do
  jogo consultando `syTmrGetCount`.
- **Risco:** cachear por tique derruba a resolucao do timer do engine (que roda a 60 Hz);
  pode mudar o ritmo do jogo. **Investigar o uso antes**, nao e ganho livre.

### B6. Substituicao dos 45 wrappers SH-4 (`asm.o` `f__*`) + ASM ARM1136EJ-S super-otimizado (`T24`)

- **Evidencia medida em `sa1g.elf` (02/12/2026):** dos `94` wrappers `W` de `asm.o`
  (`0x00037000..0x00053000`), `zfpu.c` sobrescreveu `49` e **`45` continuam caindo em emulacao de
  banco de registradores SH-4 (`f__*`)**: `3` de malha/colisao (`polygon_find_floor`,
  `polygon_find_heights`, `mesh_point_distance2_across`), `17` de vetores/matrizes/interpolacao
  (`vector_inner_product*`, `vector_magnitude*`, `vector_unit*`, `vector_dot_from`,
  `point_distance*`, `angle_arc_tan2`, `matrix_calc_point`, `matrix_load_parent`,
  `point_project_centered`, `weighted_sum`, `weighted_sum_angles`) e `25` de Ninja/view/luz/cor
  (`njProjectScreen`, `njClipZ`, `njRotateView*`, `njTranslateView*`, `create_light`, `color_*`,
  `palette_mix` etc.).
- **Acao:** ranquear chamadas/instrucoes das `45` `f__*` e reescrever os nucleos quentes (incluindo
  `sa_ftrv` / `njCalcPoint` / `matrix_calc_point` / `vector_inner_product*` / `polygon_find_*`) em
  **ASM ARM1136EJ-S (ARMv6 + multiplicador DSP de 1 ciclo: `SMULL`/`SMLAL` 64-bit, `SMMUL`/`SMMLA`,
  `CLZ`, barrel shifter)** evitando o trafego de soft-float `libgcc` (`__aeabi_fmul`/`__aeabi_fadd`).
- **Validacao:** `tools/novfp.sh` (`0` instrucoes VFP) + paridade contra `f__*` no `host-selftest`
  + reducao medida em `tools/instr.sh` + `hash_ref: IGUAL`.

### B7. Escalonamento / LOD logico das IAs secundarias que roubam CPU (`T25`)

- **Evidencia medida (`Sonic Adventure 1 (Zeebo eNAND).log`, `689,3 s`):** quando se joga com Sonic,
  `src/player/npc.c` instancia o Tails completo em `player_work[1]`. `tails_step` consumiu
  **`54.098 ms` self** (`31.186` chamadas, **`1,735 ms/call` — mais caro que o proprio `sonic_step`
  com `1,664 ms/call`!**), alem de dobrar `world_collect_near_players` e `stg01:footprints_run`
  (`13.797 ms` self), mesmo quando o Tails esta fora de camera (`unseen > 0`), voando alto ou em
  `NPC_WAIT`/`NPC_HIDDEN` (`y = 1.000.000`).
- **Escopo da auditoria:** `src/player/npc.c` (Tails acompanhante), `src/player/race.c`
  (Sonic/Eggman IA nas corridas do Tails), `src/player/rival*.c` (batalhas de rival),
  `modules/b_robo/` (Zero), `src/player/amy_bird.c`, `src/player/fish.c`, `src/object/animal.c`
  (`3.708 ms` self / `1,086 ms/call`) e badniks ambientais (`src/enemy/amenbo.c` `2,300 ms/call`,
  `saru`, `kani`, `unidus`, `spinna`).
- **Acao:** sempre sob `!demo_playing` (preservando `hash_ref: IGUAL` nas demos attract): suspender
  `tails_step` e a coleta de mundo de `player_work[1]` em `NPC_WAIT`/`NPC_HIDDEN`/`NPC_GONE`;
  decimar colisao de malha pesada e desligar `footprints_run` quando o acompanhante estiver fora de
  vista (`unseen > N`) ou em voo sem controle humano na porta B (`mode != NPC_PAD`); decimar
  `ground_below` por distancia a camera em `animal_step` e badniks distantes.

### B8. Sub-menu `EFEITOS DE FASE & CPU` no `zmenu` (`L+R+Baixo`) para toggles ao vivo (`T26`)

- **Auditoria completa dos 41 modulos:** `ports/zeebo/docs/submenu-features-fases-zmenu-2026-12-02.md`.
- **Evidencia:** alem de `footprints_run` (`13.797 ms` self em `stg01`) e `beach_bkusa_step`
  (`7.697 ms` incl em `stg01`), cada fase e hub traz tasks puramente cosmeticas que custam CPU/draw:
  neve e rastro em `stg08` (`snow_trail.c`, `snowfall.c`), folhas em `stg02`/`adv02`, espelhos
  duplicando player+aneis em `stg03/mirror.c`, ondas por vertice em `stg01/sea.c` e `b_chaos4/swamp.c`,
  chuva com raycast em `b_chaos0/rain.c`, multidoes `crowd.c` (`adv00`/`adv02`/`adv03`) + trafego
  de `adv00/traffic.c`, enxames/fauna (`stg09/flies.c`, `stg12/jellyfish.c`, `stg01/school.c`,
  `stg05/bat.c`+`spider.c`, `amy_bird.c`), sombras de aneis/entidades e lens flares.
- **Design de UI e persistencia:** como a Pagina 0 do `zmenu` (`zhud.c:2149`) ja usa `374/413 px`
  (`22` linhas), adicionar 1 linha `EFEITOS DE FASE / CPU -> SUB-MENU` (ou aba `L/R`) abrindo
  `menu_page = 1` com 8 chaves persistidas em `udata/gfx.cfg` (`footprints`, `partner_ai`,
  `flora_fauna`, `weather`, `crowds`, `mirrors_water`, `shadows`, `fx_glare`), ignoradas quando
  `demo_playing != 0` para manter `hash_ref: IGUAL`.

## C. Textura e banda (so no console)

### C1. ATITC

- 6:1 para RGB (24 -> 4 bpp) e 4:1 para RGBA (32 -> 8 bpp), confirmado no guia. Reduz a
  pegada e melhora o cache de 8 KB. **Bloqueio conhecido:** nao ha codificador no host; o
  `TEX16=1` atual e so 16 bits linear.

### C2. Texturas menores onde nao se nota

- Com cache de 8 KB (64x64x16bpp otimo), uma textura 256x256 e miss garantido em cada
  acesso. Reduzir resolucao de texturas de objetos pequenos/distantes e mais barato que
  ATITC e nao depende de encoder.
- **Como medir:** nao ha medicao no zeebx (rasterizador de CPU); julgar por imagem e pela
  contagem de uploads (`ttex`).

## D. Descartadas (com motivo)

- **`surface_scale`/DYNRES:** o gargalo e CPU do jogo, nao fill; ja implementado atras de
  flag e desligado por decisao (DYNRES=0).
- **VBO com `GL_LIGHTING`/skinning:** nao usamos `GL_LIGHTING`; iluminacao e por software
  no jogo, como o guia manda.
- **Limite de 65.535 vertices por mesh:** **nao existe no guia** (procurei 65535, 65.535 e
  "16-bit index"); nenhum meshset nosso chega perto disso.
- **Recompressao de texturas (deflate/UCL/zstd):** ja medido e descartado; PVM e VQ e
  quase nao comprime.
- **PRS mais rapido:** `tprs` mediu ~23 MB/s e o carregamento nao e o gargalo do quadro.

## Fatos do guia usados aqui (e uma correcao)

Fonte: `zeebo-emulator/research/docs/sdk-extract/ZeeboDeveloperGuide0.97.md`.

- Cache de textura **8 KB**, otimo 64x64x16bpp / 32x128 (secao de texturas). E oficial,
  nao "relato de forum".
- **1.6M triangulos/s** (linha 238) e oficial.
- Teto de **35 fps** para evitar flicker (linha 3504); >30 fps e possivel em VGA (linha
  526).
- ATITC 6:1 / 4:1; clipping e iluminacao por software; VBO sem aceleracao com
  `GL_LIGHTING` ou matrix-palette skinning.
- O relatorio do DeepSeek (dump em `deepseek-chat-etapas-render-3d-gles1.md`, resposta 15)
  erra ao dizer que 1.6M/s nao e oficial, que a meta era 30 fps, e ao atribuir ao guia um
  limite de 65.535 vertices.

## Resultados medidos (2026-11-24, noite)

**A3 (cache da modelview) — FEITO.** `model_flush` guarda os 16 valores e o
`zstrip_model_begin` compara durante a copia que ja fazia (sem segunda passada; a flag e
consumida quando carrega, senao o mesmo modelo flushado duas vezes carregava de novo).

```
                antes        depois
LoadMatrixx     968.657      635.484   (-34%, -136/quadro)
instrucoes      23.100 M     23.139 M  (+0,17%)
```

**A2 (juntar strips translucidos) — MEDIDO E DESLIGADO.** Dois strips vizinhos no pool com
o mesmo estado entram num `DrawArrays` so e economizam 8,1% das chamadas (824.465 ->
757.656 em 60 s), com **zero** custo de instrucoes. Mas o strip concatenado gera o
triangulo de ligacao entre o ultimo vertice de um e os dois primeiros do outro: sem
vertices degenerados isso desenha geometria espuria (10.659 pixels diferentes no mesmo
quadro). Fica atras de `Z_TJOIN` (0 por padrao) ate inserir degenerados, o que exige copia
no pool.

**Instrumentacao que ficou:** `vprof binds de textura / texturas distintas / runs
translucidos / vertices translucidos / strips unidos` por janela (o ultimo so aparece quando
`Z_TJOIN=1`, porque com a uniao desligada ele e sempre 0). Texturas distintas usa
hash aberto de 512 (a varredura linear custava 1,7% do guest).

**Descoberta que muda a prioridade:** o batching opaco **ja funciona** (6 draws por
quadro); 155 dos 161 draws do zstrip sao translucidos, um por strip, e a ordem por z
impede agrupar. O alvo de A1/A2 nao e o opaco.

## Ordem sugerida

1. **A3** (cache de modelview) e **A1** (agrupar por textura): menor risco, maior efeito
   no console, mediveis por contagem.
2. **A2** (juntar draws) depois de A1, porque compartilham a mesma reorganizacao.
3. **B1** (inversa com cache) e **B2** (identidade no mul4x4): ganho de CPU medivel no
   zeebx, risco baixo.
4. **B3/B4** (colisao e sqrtf) exigem investigacao antes.
5. **C1/C2** so quando houver encoder ATITC ou decisao sobre reduzir texturas.
