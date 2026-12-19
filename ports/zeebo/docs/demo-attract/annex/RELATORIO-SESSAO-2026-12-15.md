# Relatório da sessão — demos/attract, áudio DC e fundo do Zeebo

Data: 15/12/2026 (madrugada; relatório emitido às 07:41 -03)
Projeto: `/home/rafaelfrequiao/projects/sonic-adventure-zeebo` (branch `demo-attract-tests`)
Escopo: fechar a investigação das sequências demo/attract (PC, Dreamcast, Zeebo), comparar com o GDI JP
original e corrigir divergências reais do port. Nada foi commitado, publicado ou apagado: a limpeza
continua pendente de autorização do Rafael.

## 1. Resumo executivo

- **Não havia regressão de lógica nas demos gravadas.** As seis demos (1, 3, 5, 7, 9, 11) batem com o
  attract do disco JP original: 1/3/5 na captura natural; 7/9/11 numa cópia do GDI com a demo 5 forçada a
  terminar. Os comportamentos estranhos apontados (Tails parada junto à cerca, Knuckles caindo/loop de GAME
  OVER, Amy parada depois de ~10 s, Big "pulando" na pescaria) são do próprio jogo original.
- **Bug real encontrado e corrigido (Zeebo):** o plano de fundo Kamui (`njSetBackColor` →
  `kmSetBackGroundPlane`) era um STUB e o applet sempre limpava preto. A demo 3 (Ice Cap, Tails) mostrava
  preto nos ~44–50 s onde o original/PC mostra o fundo claro `0xcccccc/0xdddddd/0xeeeeee`; o mesmo valia
  para outros estágios que usam `njSetBackColor` (Beach act 2, Windy, Highway etc.).
- **Correção aplicada e validada:** implementado `kmSetBackGroundPlane` + desenho do plano de fundo no
  `zstrip.c` (clear para cores iguais ou quad de gradiente com os 3 cantos, como `Scene::back_plane` do PC).
  As 6 demos Zeebo foram recapturadas em GPU com o fix e as montagens 3-up refeitas.
- Gates executados: `make -C ports/zeebo`, `ports/zeebo/check.sh`, `make -C ports/zeebo host-selftest`,
  `ports/zeebo/tools/novfp.sh` — todos OK. Faltam gates de release normal e `hash_ref check` (ver §6).

## 2. Cronologia

1. **Vídeos PC/DC/Zeebo (sessão anterior e início desta):**
   - PC: 6 demos em `SSD500/sa1-demo/videos/pc/demoN.mp4` (referência de 640×480, 30 fps).
   - DC: áudio real resolvido com patch no Flycast (`/mnt/200GB/sa1-g3/flycast/core/rend/gles/gles.cpp`,
     `gles.cpp` com `do_swap_automation`/`AudioSamplesGenerated`) e script `~/sa1-demo/dc_video_av.py`; `demoN_audio.mp4` das 6 demos copiados para
     `SSD500/sa1-demo/videos/dc/`. Contagem de quadros e duração iguais às do PC:
     1290/43,000 s, 1639/54,633 s, 3600/120,000 s, 1366/45,533 s, 1019/33,967 s, 2181/72,700 s.
   - Zeebo: recompilação do `zeebx-headless` (GPU, marcador `#END`/`ZEEBX_HEADLESS_STOP_PRESENTED`),
     encoder `~/.hermes/cache/scratch/zb_encode_gpu_new.py`, geração de `demoN_gpu.mp4` e
     `demoN_sync_gpu.mp4` (6/6).
   - Montagem 3-up (`videos/side_by_side/demoN_3up.mp4`, 1920×480 com áudio).
2. **Feedback do Rafael sobre as demos:** demo 3 com fundo preto no Zeebo no lugar do branco; suspeita de
   Tails presa, Knuckles caindo (demo 5), Amy parada (demo 7), Big "pulando" (demo 11). Pergunta sobre o
   GDI original JP para gravar os attracts.
3. **Captura do GDI JP original** em `orig/sa1jp.gdi` com `flycast-capture`, Xvfb `:246`, cursor oculto,
   rawvid via FIFO + x264 crf20 e `SA1_AUDIO_DUMP`/`SA1_VIDEO_MARKERS`. Saída em
   `SSD500/sa1-demo/videos/orig_jp/run1/`.
4. **Análise do attract natural original:** eventos/demos 0→1, 2→3, 4→5; demo 5 entra em loop de GAME OVER
   e nunca chega a 7/9/11. Comparação de imagem 32×24 cinza com os vídeos PC.
5. **Correção do bug de fundo no applet Zeebo** (`zkamui.c`, `zstrip.c`, `zstrip.h`) e validação da demo 3.
6. **Truque `skip5` no GDI original:** cópia em `~/.hermes/cache/scratch/videos_tmp/orig_skip5/` com o
   primeiro sample de `K_KNUCK.BIN` trocado por `0xffffffff` (end marker) para a demo 5 terminar no primeiro
   passo e o attract avançar para 6/7, 8/9, 10/11. Captura em `orig_jp/run_skip5/`.
7. **Verificação das demos 7, 9 e 11** contra o original `run_skip5` e conclusão de paridade das 6 demos.
8. **Recaptura Zeebo com o fix** das demos 1, 5, 7, 9, 11 (demo 3 já estava feita), regeneração dos
   encodes e das montagens 3-up; gates e documentação em `RESULTADOS.md` (seção G3-H).

## 3. Achados das demos contra o GDI JP original

Tempo em `live_ref/` é o tempo da série de JPGs a 2 fps (não o tempo absoluto do mp4).

### run1 — attract natural (`orig_jp/run1/capture_video.mp4`, 39142 quadros, 1304,733 s)
- Evento 0 (Tails/Sonic/Amy na Egg Carrier) seguido de demo 1 (Sonic, Speed Highway) em ~24–67 s;
  casamento com `pc/demo1.mp4` (faixa PC 0..1244; MAD mediano ~7,5, mínimo 2,6, picos até 22 em
  transições/partículas).
- Logo/título ~84–90 s; evento 2 ~100–176 s; **demo 3 (Tails, Ice Cap) em 178,5–233 s**; casamento
  live 178,5 s → PC frame 0 e live 233 s → PC frame 1625, MAD mediano 6,3 (mín 1,2; picos até 24 em
  transições de névoa/partículas). O trecho final da Tails na cerca é igual no original.
- Logo/título ~242–255 s; evento 4 e **demo 5 (Knuckles, Red Mountain) a partir de ~305 s**: Knuckles cai,
  GAME OVER, a demo reinicia e repete (com cutscenes de dica no meio) indefinidamente, sem avançar.
  Quadros casam com `pc/demo5.mp4` (MAD mediano 2,5; mín 0,4; picos até 8,7 nas trocas de tentativa). Bate
  com `engine/tests/dreamcast.md` (Knuckles reinicia
  após 1046/654/654 amostras no release e no disco original). Logo, demo 7/9/11 não são alcançáveis pelo
  attract natural original.

### run_skip5 — demos 7, 9 e 11 (`orig_jp/run_skip5/capture_video.mp4`, 37330 quadros, 1244,333 s)
Cópia do GDI com `K_KNUCK.BIN` começando por `0xffffffff` (o GDI original não foi modificado).
- Demo 7 (Amy, Shelter) ~720–765 s: live 720 s → PC frame 40 (1,3 s) ... live 766 s → PC frame 1341
  (44,7 s), MAD mediano 2,5 (mín 1,1; máx 9,8); Amy parada depois de ~10 s é igual no original.
- Demo 9 (E-102, Windy Valley) ~882–920 s: live 882 s → PC frame 0 ... live 920 s → PC frame 1015
  (33,8 s), MAD mediano 9,6 (mín 1,1; picos até 22,8 em HUD/efeitos); progressão de quadros idêntica.
- Demo 11 (Big, Beach) ~993–1065 s: live 993 s → PC frame 19 (0,6 s) ... live 1064 s → PC frame 2132
  (71,1 s), MAD mediano 3,3 (mín 1,3; máx 14,3); pescaria com linha 25 m → 4 m, peixe ~20 s e Big andando
  depois é igual no original.
- **Conclusão:** as 6 demos (1/3/5/7/9/11) batem com o disco JP original; não há regressão de lógica do
  decomp/port. Traces PC×DC×Zeebo também são idênticos nos trechos comparáveis, exceto a divergência já
  conhecida da demo 11 no passo 3875 (`ay` −1 no DC).

## 4. Bug do plano de fundo no Zeebo — causa e correção

### Causa
- `ports/zeebo/zkamui.c`: `STUB(kmSetBackGroundPlane)` (função do Kamui chamada por `njSetBackColor`).
- `ports/zeebo/zstrip.c`: `zscene_game_frame()` fazia `glClearColor(0,0,0,1)` sempre.
- Em `modules/stg08/icecap.c`, a Ice Cap act 2 chama `njSetBackColor(0xcccccc, 0xdddddd, 0xeeeeee)` no
  SKY_START. Quando o sky object não é desenhado na transição de névoa (`player_work[0]->pos.y >
  -FOG_CLOSING` ou `< -FOG_OPENED`, fora da faixa [-FOG_OPENED, -FOG_CLOSING]; ~44–50 s da demo 3),
  PC/original mostram o fundo claro; o Zeebo mostrava preto. O mesmo mecanismo afeta Beach act 2 (`0x444cff`), Windy
  modo branco (`0xffffff`), Highway, etc.

### Correção (working tree, sem commit)
- `ports/zeebo/zstrip.h`: declaração `void zstrip_set_back_colors(unsigned c0, unsigned c1, unsigned c2)`.
- `ports/zeebo/zstrip.c`:
  - `zback_col[3]` guarda as cores RGB (ARGB & 0xffffff) dos cantos cima-esq, cima-dir, baixo-esq.
  - `zscene_game_frame()`: se as três cores são iguais, usa `glClearColor`; se diferentes, limpa preto e
    chama `draw_back_plane()`. O quad de tela cheia usa `glOrthox(0, 640<<16, 480<<16, 0, SCREEN_NEAR,
    SCREEN_FAR)`, `GL_FIXED`, cores RGBA8; o quarto canto é `direita + baixo - esquerda` saturado em
    0..255, como `Scene::back_plane` do PC. Desliga depth/blend/textura/fog/alpha/cull/scissor, desenha
    `GL_TRIANGLE_STRIP`, restaura depth mask/test e chama `gl_shadow_reset()` para ressincronizar os
    caches de estado GL do zstrip.
- `ports/zeebo/zkamui.c`: implementa `kmSetBackGroundPlane(void *pVertex[3], int type, int size)`; define
  o layout de `KMVERTEX0` (8 campos de 4 bytes; `color` em offset 24), lê `uBaseRGB.dwPacked` dos três
  vértices e chama `zstrip_set_back_colors`.
- Limitação conhecida: a cor entra no clear do quadro seguinte (latência de no máximo 1 quadro em trocas
  de sky/estágio); não aparece nas demos validadas.

### Validação
- Build do applet: `make -C ports/zeebo` (7 s).
- Build demo 3 com `TRACE=1 TRACE_DEMO=3 ZMAT=2 ZFMA=1 ZFLOATS=1 ZRZ=1 ZEXACT=2 AUDIO=1`,
  756/756 objetos; captura `zeebx-headless` GPU 155 s; encode `_gpu`/`_sync_gpu`.
- Comparação ORIGINAL/PC/ZEEBO em 20, 30, 44, 46, 48, 50, 51, 52, 53 s: o fundo claro aparece no ZEEBO
  em 44–50 s, sem pretos indevidos (restam diferenças sutis de tom/neve). Evidência:
  `videos/orig_jp/evidence/demo3_tail_after_fix.png`.
- Recaptura das demos 1, 5, 7, 9, 11 com o fix; `_sync_gpu` mantém 1290/1639/3600/1366/1019/2181
  quadros; conferência visual em amostras das 6 demos sem tela preta/fundo cobrindo cena
  (`evidence/zeebo_fix_all_compare.png`).

## 5. Artefatos e arquivos

### Código/documentação alterados (não commitados)
- `ports/zeebo/zkamui.c` (+24/-1 aprox.)
- `ports/zeebo/zstrip.c` (+83)
- `ports/zeebo/zstrip.h` (+3)
- `ports/zeebo/docs/demo-attract/annex/RESULTADOS.md` (seção G3-H adicionada)
- `ports/zeebo/docs/demo-attract/annex/RELATORIO-SESSAO-2026-12-15.md` (este relatório; novo/não rastreado)
- Já estavam modificados antes: `config/1st_read/{kernel,order}.txt`; há também não rastreados antigos
  (`.hermes/`, bmps, toolchain etc.). Nada foi commitado/pushed.

### Vídeos no SSD (`/media/rafaelfrequiao/SSD500/sa1-demo/videos/`)
- `pc/demoN.mp4` — referência PC das 6 demos.
- `dc/demoN.mp4` (silenciosos antigos) e `dc/demoN_audio.mp4` (6/6 com áudio real).
- `zeebo/demoN_gpu.mp4` e `zeebo/demoN_sync_gpu.mp4` — 6/6, recapturados com o fix.
- `side_by_side/demoN_3up.mp4` — 3-up DC|PC|Zeebo (1920×480, com áudio), refeitos com o Zeebo corrigido.
- `orig_jp/run1/` — `capture_video.mp4` (327 MB), `audio.raw`, `video_markers.tsv`, `live_ref/` (JPG 2 fps).
- `orig_jp/run_skip5/` — `capture_video.mp4` (254 MB), `audio.raw`, `video_markers.tsv`, `live_ref/`.
- `orig_jp/evidence/` — `demo3_tail_after_fix.png`, `orig_live_sheet6.png`, `skip5_sheet6/7/8.png`,
  `zeebo_fix_all_compare.png`, `orig_live_match.tsv`, sheets PC de demo 3/7/11.

### Backups e temporários (limpeza pendente)
- `~/.hermes/cache/scratch/videos_tmp/old_zeebo_demo3/`
- `~/.hermes/cache/scratch/videos_tmp/old_zeebo_bgfix_all/`
- `~/.hermes/cache/scratch/videos_tmp/old_side_by_side_bgfix/`
- `~/.hermes/cache/scratch/videos_tmp/orig_skip5/` (cópia de 1,2 GB do `track03.bin` com o patch; original
  `thirdparty/sonic-adventure/orig/` intacto)
- `~/.hermes/cache/scratch/videos_tmp/gpu_d*/` (workdirs de captura; raws grandes removidos após encode)
- `~/.hermes/cache/scratch/videos_tmp/mods/sa1g.demoN_bgfix.mod` (mods de captura com o fix) e `sa1g.demoN.mod`
- Logs em `~/.hermes/cache/scratch/videos_tmp/` e `/tmp/zb_*.log`
- Ryzen (não tocado): `/mnt/200GB/dctmp_av`, `~/sa1-demo/videos/dc/`, sink `dcnull`.
- `build/zeebo/sa1g.mod` atual é TRACE demo11 + flags de investigação + fix (`7e41dadc…`, igual a
  `scratch/videos_tmp/mods/sa1g.demo11_bgfix.mod`); fullset
  (`~/zeebo-roms-fullset/Sonic Adventure 1 (Zeebo Port)/mod/199258115/sa1n.mod`) continua o antigo
  `4ecbf92492bdbef5…`, sem o fix.

## 6. Gates e pendências

### Executados com sucesso
- `make -C ports/zeebo`
- `ports/zeebo/check.sh` (applet: swaps=173, texturas=9; pad e timer OK)
- `make -C ports/zeebo host-selftest` (PASSED, 0 falhas)
- `ports/zeebo/tools/novfp.sh build/zeebo/sa1g.elf` (0 instruções VFP)

### Pendentes
1. Rebuild de release normal (`AUDIO=1`, sem `TRACE`/`PROF`) com o fix; rodar `CHECK_GAME=1` e
   `hash_ref check`; se o hash de desenho mudar de propósito, regenerar `tools/estado_hash.ref` e
   justificar.
2. Decidir com o Rafael se publica/instala no fullset e se a base é normal ou demo exata.
3. Commit/push somente com pedido explícito; revisar `config/1st_read/{kernel,order}.txt` e não rastreados.
4. Limpeza dos temporários/backups listados em §5, do `build/zeebo` e do ryzen — só após o OK do Rafael.
5. Captura no console real (o Rafael disse que fica para depois) para confirmar o attract/Knuckles loop no
   hardware.
6. Atualizar `STATUS.md`/`ROADMAP.md` do demo-attract se o escopo for aprovado; registrar a lição numa
   referência da skill (a `SKILL.md` está no limite de 100.000 chars e recusou o patch).
7. Diferenças visuais menores de névoa/tonalidade/saturação no Zeebo não foram atacadas (não eram o bug
   de fundo preto).

## 7. Scripts úteis usados nesta sessão (em `~/.hermes/cache/scratch/`)
- `orig_jp_capture.sh OUT SEG [GDI]` — captura Flycast (Xvfb :246, cursor oculto, rawvid FIFO, áudio/markers).
- `zb_gpu_fix_all.sh 1 5 7 9 11` — build/captura/encode Zeebo com o fix.
- `zb_encode_gpu_new.py N` — encode `_gpu`/`_sync_gpu` a partir de `times.tsv`/`audio.wav`.
- `side_by_side_3up.sh 1 3 5 7 9 11` — montagem 3-up com áudio.
- `videos_tmp/zb_gpu_bgfix_job.log` — log da recaptura Zeebo.
