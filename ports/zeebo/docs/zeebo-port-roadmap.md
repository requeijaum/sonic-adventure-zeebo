# Roadmap Canônico — Sonic Adventure 1 no Zeebo

Repositório de trabalho: `requeijaum/sonic-adventure-zeebo`, branch `zeebo-port`
(fork de `reshaped/sonic-adventure`), código do port em `ports/zeebo/`.
Este é o documento canônico de **arquitetura, estado consolidado e riscos**; o diário
detalhado de execução vive em `roadmap-ate-o-titulo.md`. O `handoff-2026-12-02.md` é
um snapshot histórico, não o estado operacional atual. As fichas técnicas anteriores
estão em `relatorio-debito-tecnico-2026-11-26.md` e `otimizacoes-propostas.md`.
Última atualização operacional: **08/12/2026**, `zeebo-port` em `1012ed7` (publicado em `origin/zeebo-port`).

## Estado operacional — 08/12/2026

- **Código e distribuição:** `zeebo-port` está em `1012ed7` e publicado em `origin/zeebo-port`. Entraram em 08/12: auditoria do relatório de áudio/SD, `LC_ALL=C` no build (ordem do `ls` no `ld -r` dependia da localidade e mudava o carimbo do `.mod`), janela de mensagens de 4 linhas (`gen_patch.py`), ajuste de legendas por largura em pixels (`gen_ptbr._fit_px`) e o trabalho do simulador x86, que está **em pausa** (seção 7). Nada de áudio/SD foi implementado. Pushes só com pedido.
- **Build atual:** `sa1g.mod` `4ecbf924…` (`24.204.412 B`, `.build_manifest` de 08/12 17h): `AUDIO=1`, `audio no modulo: ligado`, título normal, 249 overlays com o carimbo único `0x134a28d4`, commit `1012ed7`. Gerado em `build/` no SSD (builds em ~3,4 min; no pendrive USB levavam ~55 min). Reprodutível: as quatro builds de 08/12 depois do `LC_ALL=C` deram o mesmo SHA-256, em dois discos; a contraprova com `pt_BR` não foi feita. O `.mod` cresceu 65.600 B sobre o de 04/12 (+64 KiB do buffer da janela de 4 linhas; medir no console). **Instalado** no fullset (ver abaixo). Áudio: BGM, vozes e SFX seguem sem escuta humana.
- **Testes:** `AUDIO=1 CHECK_GAME=1 CHECK_PTBR=0 check.sh` terminou com exit 0 em 08/12 (2 h 31 min no pendrive): `752/752` objetos, `0` duplicatas e indefinidos, `novfp` 0, legendas dentro do baseline novo, `hash_ref` IGUAL sem o pak, `LOGO → título → menu`, 2.610 quadros, `0` armadilhas, pilha do jogo no pico de 19.040 B (14,5%); `info: boot: livre 64,00 MiB [zeebx]`. O gate PT-BR foi rodado à parte, com os paks regerados: `hash_ref: IGUAL (com sa1_tex_ptbr.pak)`. É resultado do zeebx, sem validação integral de gameplay nem do console físico. `make test` completo não foi repetido em 08/12.
- **Instalação (fullset):** atualizada em 08/12 nos dois layouts (`Zeebo Port` e `Zeebo eNAND`), com backup prévio em `~/.cache/sa1z-backup/20261208-172005` (0 falhas no `sha256sum -c`). `sa1n.mod` `4ecbf924…`, overlays `0x134a28d4` x249, `.ztx` novos, `sa1_tex_ptbr.pak` e `sa1_tex_en.pak` novos; eNAND com 82 arquivos e 503,32 MiB. `verify_install.py --strict`: rc 0, 0 itens diferentes. `udata/` (188 B) não foi tocado. `.ztx` e paks soltos são hard links para `build/zeebo` (mesmo sistema de arquivos).
- **Texturas:** `sa1_tex_ptbr.pak` (`11.338.645 B`, `~10,81 MiB`, 125 containers, 375 slots, 19 aliases de cartões de missão JP→US/PT, incluindo os 5 `mission_g_b*` PT gerados; sha256 `41c25453…`) com 0 falhas no verificador; `sa1_tex_en.pak` do build regerado com o disco USA (32 containers, GBIX do JP, sem `AVA_GTITLE0`, que corrompia o título EN). Verificados no zeebx: seletor, seleção de arquivo/personagem, cartão de missão e pause. Só por decodificação offline: cartões de missão, placares e tutoriais. Ainda não vistos em jogo: letreiros de fase, tutoriais, Chao e placares. Ver `texturas-ptbr.md`.
- **Pendências críticas:** desvio relatado nas demos; verificação em jogo das texturas (letreiros, tutoriais, Chao, placares) e do áudio da build de release; legendas de **resumo** (prefixo TAB: 24/58/119 entradas PT/EN/ES acima de 512 px, fora do ajuste) e 1–2 linhas com o `.ztx` real sob o código novo; validação em Zeebo físico. O estudo de áudio Hi-Fi e split-SD segue como **proposta não validada no aparelho**. Plano na seção 7.
- A árvore tem `relatorio-oportunidades-otimizacao-2026-12-03.md` modificado e, não rastreados, `relatorio-qualidade-audio-e-sdcard-2026-12-04.md`, `checklist-teste-zeebo-fisico.md` e as ferramentas novas em `ports/zeebo/tools/` e `ports/zeebo/tests/`; preservá-los. `todo.md` e `sa1n.bmp` ficam fora do git (`.git/info/exclude`).

---

## 1. Objetivo

Rodar o Sonic Adventure 1 completo no Qualcomm Zeebo a partir das **fontes C do decomp matching**
(`reshaped/sonic-adventure`), com backend gráfico próprio em OpenGL ES 1.0 fixo (hardware T&L
Adreno 130), áudio via `IMedia` (QDSP-5 MP3 + IMA ADPCM), sistema de arquivos VFS `ZPAK` sobre
`IFileMgr` (BREW 4.0.2), controles USB HID / Z-Pad / Boomerang (incluindo Co-op 2P), menu de
configuração ao vivo (`L+R+Baixo`) e localização multi-idioma (`PT-BR`, `EN`, `ES`, `JP`),
cabendo na eNAND de 1 GB e no heap de 32 MB do console, sem versionar nenhum asset proprietário.

Alvo de referência: **JP HDR-0001 v1.007** (base matching do decomp) + extração opcional offline
de textos/ativos do disco **USA Rev A** sem bytes de ROM no git.

---

## 2. Alvo técnico e medições históricas

Os valores históricos de distribuição e desempenho não são medições atuais do aparelho; a memória efetivamente disponível ao SA1 no Zeebo real ainda precisa ser medida.

| Item | Valor |
|---|---|
| CPU | ARM1136EJ-S (`MSM7201A`, ARMv6 + multiplicador DSP de 1 ciclo `SMULL`/`SMLAL`/`SMMUL`/`CLZ`), **sem VFP/NEON** (`0` instruções VFP exigidas pelo gate `novfp.sh`) |
| GPU | Adreno 130 (Imageon 3D): **GLES 1.0 core** + extensões Qualcomm/OES (`AEEIID_GLES11 = NULL` no console real, confirmado nos dumps 2–4; VBO via `eglGetProcAddress`, paletas `GL_PALETTE8/4_*_OES`, `MIRRORED_REPEAT`, `0` bits de stencil) |
| OS / API | BREW 4.0.2, Zeebo SDK 1.2.4, `IMemCache1` (`0x0106e415`) para flush D-cache + invalidate I-cache em overlays ARM |
| Tela | `640×480` nativa (com suporte ao vivo a `dynres` via `EGL_QUALCOMM_surface_scale`, `res3d` com HUD 480p nítido e Widescreen `16:9` anamórfico) |
| Memória | Heap de referência documentado: `32 MB` por app; capacidade real e maior bloco para SA1 precisam de medição no aparelho. A build instalada histórica tinha `24.133.548 B` (SHA `823f28fd…`, carimbo `0x5d2f0fd3`) e a atual `24.134.460 B` (`f97bcf69…`); não extrapolar uma folga física a partir disso ou do zeebx. |
| Distribuição | Historicamente a eNAND tinha `76` arquivos / `419,04 MiB` JP, ou `79` / `467,05 MiB` JP+EN; os dois layouts instalados não estão sincronizados com o build atual e não incluem o pak PT. |
| Validação | O último log de 04/12 (`check_full5.log`) passou no zeebx com `2.612` quadros e dois gates de desenho; a maratona histórica eNAND teve `952 s`, `34.691` quadros e `0` faults reportados. Testes no aparelho e campanha ponta a ponta continuam pendentes. |

---

## 3. Arquitetura entregue em `zeebo-port`

```
Jogo + 249 Overlays ARM (src/, modules/, events/ do decomp, 752/752 objs, 0 indefinidos)
  |-- Overlays dinámicos (.ovl OVL3/OVL4 c/ build_stamp + IMemCache1 D/I-cache sync)
  |-- 3D T&L Hardware (zlive.c + zstrip.c): GL_FIXED, scache 768 KB + VBO estático ARB/QCOM,
  |     Lantern Engine inteira (PL_*.bin), mipmaps PVR nativos, envmap 8.8, corte step 1
  |-- PVR Decoder (assets/pvr.c): 16 bpp direto, Morton tesseral Z-order, PALETTE4/8, 15.955/15.955 OK
  |-- Matemática ARM11 sem VFP (zfpu.c, softfloat.c, zmotion.h): 49 primitivas Ninja em C/inteiros,
  |     sqrtf/rsqrtf inteiras, interpolação esquelética Q16 + LUT 1/span, culling de hierarquia
  |-- Áudio QDSP-5 (zaudio.c -> IMedia): MP3 joint-stereo c/ loop exato, vozes .zva 16 kHz c/
  |     notify + lip-sync zADXT_GetStat/GetTime, 113 bancos SFX .zsf ZSF2 deduplicados (14 kHz)
  |-- Vídeo FMV (zmovie.c + pl_mpeg): MPEG-1 320x240 30 fps em sa1_video.pak (~5,1..11,2 ms/f, 0 drops)
  |-- Sistema de Arquivos (zgdfs.c + zfile.c): GDFS -> VFS ZPAK v1 O(log N) + stubs virtuais ZVIRT
  |-- Saves, DLCs e Controles (zshinobi.c, zhid.c, zboom.c): udata/sa1vmu*.bin, PIP VMU 48x32,
  |     8 DLCs oficiais de 1999 offline, Z-Pad + Boomerang + 2 Controles USB HID (Co-op Tails)
  |-- Localização ZLOC v1 (zloc.c + gen_ptbr.py): FNV-1a 64 bits, PT-BR/EN/ES e JP original,
  |     compositor UTF-8 24x24; limite da janela e clipping de bitmap pendentes de correção
  +-- HUD Profiler & zmenu ao vivo (zhud.c): L+R+Esquerda (profiler CPU/GPU/tasks) e L+R+Baixo
        (duas páginas; seletores de idioma, vozes, pacote de texturas, debug e qualidade)
```

A estrutura representa funcionalidades existentes, não comprovação de todas as fases em hardware.

---

## 4. Marcos históricos concluídos e validação física pendente

As entradas registram entregas em código e testes históricos; `M10` no Zeebo físico permanece pendente.

| Marco | Entrega Verificada | Evidência / Commit |
|---|---|---|
| **M0–M7** | Bring-up ARM32, corrotinas `zctx_switch`, arena `zdc_ram`, `752/752` objetos, `249` `.ovl` (`0` duplicatas, `0` indefinidos, `0` armadilhas em `ztraps.c`) | `bcfa898`, `8d99b21`, `305d76a` |
| **M6 / O3** | Vídeo Sofdec `.SFD` em tela cheia + reencode MPEG-1 `320×240` `30 fps` em `sa1_video.pak` (`Work = 5,1 ms/f`, `0` quedas) | `5d43081`, `be6e0c9`, `42ec018` |
| **M8** | Todos os estágios, 6 Adventure Fields, subgames, Chao Gardens/Race e chefes (`84` linhas do menu de debug, `11/11` novas com `0` faults) | `5d43081`, `fba6775`..`24eaf1f` |
| **O1–O5** | Enxugamento eNAND: `1.524,4 MiB / 2.677 arqs` → **`419,02 MiB / 76 arqs`** (`ZPAK` v1 `2.048 B`, `ZSF2` deduplicado, `.zva` `16 kHz`, MP3 sem loop duplicado) | `be6e0c9`, `pack_enand.py` |
| **P1–P5** | Decode PVR 16 bpp + Morton Z-order, `scache` + VBO via `eglGetProcAddress`, poda de `Step`, *Lantern Engine* inteira e **Maratona P4 de `945,4 s` (`34.522` quadros, `+30,4%` sobre o baseline)** | `328c6d4`, `42ec018` |
| **Math M1–M4** | `49` primitivas Ninja fora de `asm.o`, `sqrtf`/`rsqrtf` inteiras, animação esquelética `Q16` + LUT `1/span`, culling de esqueletos e opções PS1 (`wobble`, `weld`, `anim`) | `6755c47`, `e4ca520`, `b622b37` |
| **QoL 1–6 + R1** | VMU LCD PIP `48×32`, Co-op 2P Tails, Câmera 360° `RX/RY`, Widescreen `16:9`, *Lantern*, 8 DLCs Sazonais 1999, 60 FPS sem flicker e carimbo `OVL3`/`OVL4` | `a9b8d26`..`be6e0c9` |
| **QoL 7 (Loc)** | Super Sonic nas fases (`supersonic=0|1|2`) + Localização `ZLOC` v1 (`ptbr.ztx` `3.030`, `en.ztx` `3.021`, `es.ztx` `3.020`), hash FNV-1a 64 corrigido, resumo por página (`518` slots), `CHECK_GAME=1` `OK` e prova visual PT-BR confirmada em tela | `3782e26`..`bbe3db8` |

---

## 5. Ciclo `T19–T26` Concluído (03/12/2026) e Validação Externa Remanescente

1. **`T19` (FEITO — `a2bd0f8`):** corrigido o crash ao falar com NPCs/Tikal em Mystic Ruins
   (`adv02`) e Past (`adv03`) em `ports/zeebo/zfield_mes.h` + `zgdfs.c`, inferindo a base DC real
   de `table_ptr` (`0x0cb48000` vs `0x0cb4a000`) e relocando apenas a árvore estrutural sem tocar
   na piscina Shift-JIS (validado nos `20` `*_mes_*.bin`, `host-selftest` e Past Act 1).
2. **`T21` (FEITO — `a2bd0f8`, `8be2b13`):** o atalho `L+R+Cima` (3 s) em partida ativa, FMVs ou
   `ADVERTISE`/`SCREEN_CARD` aciona o caminho nativo de saída limpa do jogo (`pad_quit_pressed`,
   `ADVERTISE->end(NULL)` e retorno `-2` em `zmovie.c`), com limpeza de `contexts[0..31]`/`zaudio`
   em `zthreads.c` e guarda `kind < placement_list->count` em `src/object/placement.c` para a linha
   `0` (`stg00.ovl`).
3. **`T20` + `T24` (FEITO — `a976af9`):** `89 de 94` wrappers `f__*` de `asm.o` substituídos por
   implementações nativas C/ASM ARM1136EJ-S sem VFP (`ports/zeebo/zarm11_asm.h`, `zfpu.c` e
   `polygon_find_floor`/`polygon_find_heights` nativos em `mesh.c`, restando apenas `5` funções
   frias de setup para paridade bit-exata), mais pré-rejeito escalar em `polygon_sweep` antes de
   `acosf`/`atan2f`/`njRotate`. Reduziu as instruções ARM em Emerald Coast (`35 s`, `PADRAO DC`) de
   `7.109 M` para **`4.908 M` (`-31,0%`)** mantendo `hash_ref: IGUAL`, e elevou a maratona eNAND de
   `952 s` para **`34.691` quadros** (`Work`/`Step`: Hot Shelter `18,7 -> 16,6 ms` / `11,7 -> 9,6 ms`,
   Ice Cap `20,9 -> 19,3 ms` / `14,0 -> 12,4 ms`, Red Mountain `20,4 -> 18,6 ms`, Emerald Coast
   `23,7 -> 22,1 ms`, Windy Valley `37,1 -> 35,9 ms`, `camera_task_step` `10.666 -> 7.648 ms`).
4. **`T25` + `T26` (FEITO — `17b428d`):** LOD lógico de `tails_step` (`src/player/npc.c` +
   `src/collision/world.c`), `animal_step` e badniks distantes sob `!demo_playing`, mais Sub-Menu
   Página 2/2 **`EFEITOS DE FASE & CPU`** (`L`/`R` no `zmenu`, `zhud.c`) com `8` toggles ao vivo
   persistidos em `udata/gfx.cfg` (`footprints`, `partner_ai`, `flora_fauna`, `weather`, `crowds`,
   `mirrors_water`, `shadows`, `fx_glare`, cortando mais `-252 M` instruções em `stg01` mesmo em
   `640×480` `32 bpp`).
5. **`T22` + `T23` + Correções Pós-Playthrough Real (FEITO — `17b428d`, `6c7ecc5`, `f3e2730`, `1a13522`, `9c709b6`):**
   - `T23` + `gen_ptbr.py` / `zloc.c`: `ptbr.ztx` (`3.040` entradas / `157.747 B`), `en.ztx` (`3.009` / `152.651 B`) e `es.ztx` (`3.008` / `161.630 B`) com `0` vazios, `0` `\n` em resumos, `10` slots de Chao Race alinhados nos 3 idiomas e suporte nativo a `º`, `ª`, `°` e `ß` no compositor `24×24`;
   - `T22`: `voice=jp|en` em `zfile.c`/`zaudio.c` + `extract_en_assets.py` gerando `sa1_tex_en.pak` (`1,89 MiB`, preservando `n_emerald` `256×64` do radar do Knuckles), `sa1_sfx_en.pak` (`9,82 MiB`) e `event_adx_en.zva` (`36,30 MiB`);
   - Colisão, analógico, UI 2D e BGM pós-playthrough (`1a13522`, `9c709b6`): clamp `[-1, +1]` + guarda `NaN` em `acosf`/`asinf` (`ninja/libm.c`, evitando `__aeabi_f2iz(NaN) == 0` em tetos, paredes Z e rampas), condicionamento radial 2D + ganho `1,18×` em `zhid.c` nas diagonais de analógicos circulares, ordenação Z 2D de `SOLID_TEXTURED` (`"GAME OVER"`) + 16 bpp sem perda em faixas 2D de UI (`h <= 64`) sob `bpp=4`, ocultação do PIP da VMU nos menus principais (`game_mode` 10/11), limpeza de `event_current` órfão em `event_unload()` + heartbeat de BGM de `5 s` (`zaudio_bgm_heartbeat`) + loop em `highway2`/`nights_a`/`nights_s`/`ssracing`, e LOD em `windy_dandelion_*` + `sai_step`.
6. **Validação em hardware físico Zeebo (`M10` externo):** pendente (execução na
   placa física: orçamento efetivo de heap BREW com serviços residentes, `IMemCache1` Harvard, EFS2
   real com containers `.pak`, watchdog cooperativo e `MIRRORED_REPEAT`). Há também pendências
   de software e testes no zeebx descritas na seção 7; T19–T26 fechados não significam projeto concluído.

---

## 6. Riscos Remanescentes e Mitigação

| Risco | Impacto | Mitigação Atual |
|---|---|---|
| Heap físico vs 64 MiB no `zeebx` | falha de carga ou `MALLOC` nulo | Medir `GETRAMFREE`, maior bloco, fragmentação e alocações ao longo de cenas no SA1 físico; a margem histórica por subtração não é medição do console. |
| CPU ARM11 sem VFP em fases abertas (`stg01` `1-1`, `stg02` `2-0`) | quedas de desempenho | T20/T24/T25/T26 foram implementados e medidos no emulador; perfis e ganhos reais no aparelho ainda exigem medição. |
| Divergência de determinismo nas demos attract | trajetórias e transições diferentes | Poda via `zfeat_mode` é bloqueada em attract/eventos, mas não se deve generalizar a todas as opções; comparar entradas e estado por tick contra a referência. `hash_ref` cobre desenho, não toda a lógica. |
| Cota de `64 KB` em `udata/` no Zeebo físico | falha ao salvar VMU/config | `udata/gfx.cfg` tem `~180–220 B`; cartões VMU cabem em `11,8..28,2 KB`; `tprof.log` só grava em arquivo quando pedido explicitamente com `prof=1L` |
| Licença e higiene de repositório | vazamento de ROM ou caminhos locais | `0` bytes de disco JP/USA no git; `-ffile-prefix-map` verificado (`0` ocorrências de `/home/` ou usuário nos binários) |

---

## 7. Plano ativo a partir de 04/12/2026

> **Decisão de 08/12/2026:** o simulador BREW/x86 (`ports/zeebo-x86/`, `plano-simulador-x86.md`, `relatorio-simulador-brew-2026-12-04.md`) está **em pausa**: fora do plano ativo até nova ordem. O trabalho fica commitado como está (o jogo ainda não roda no simulador; faltam overlays `.ovl` e `IMediaMA5.dll`).

As frentes abaixo podem ser trabalhadas em paralelo quando não disputarem o diretório de build. São pendências, não indicação de conclusão; tarefas com escrita em instalação, pacotes de distribuição ou firmware exigem autorização apropriada e preservação dos arquivos do usuário.

### A. Release reproduzível e instalações coerentes

- [x] **08/12:** fluxo de release cumprido: `backup_install.sh` (0 falhas), `AUDIO=1 CHECK_GAME=1 CHECK_PTBR=0 check.sh` (exit 0), gate PT-BR à parte (`IGUAL`), `.build_manifest` conferido (áudio ligado, carimbo único), `release.sh`, `pack_enand.py --sync-code` e `verify_install.py --strict` (rc 0) nos dois layouts. Sem trocar referências de hash.
- [x] **08/12:** áudio da release medido no zeebx (`relatorio-verificacao-audio-2026-12-08.md`): título, menu, corte inicial com vozes e 5 cenas de jogo; faixa certa e andamento exato (correlação 0,90–1,00 com os MP3, desvio ≤ 4,5 ms), vozes JP casam com `event_adx.zva` (clipes 931–941), sem falha de reprodução; estouro do título vem da fonte. **Não resolvido:** corte seco de ~200 ms aos 79 s do corte inicial (causa desconhecida). **Escuta humana (Rafael, 08/12):** os 10 trechos (`~/zeebo-audio-verificacao-20261208/`) sem problema percebido; o corte de ~200 ms aos 79 s não está em nenhum trecho. Falta: SFX além de presença, FMVs, vozes EN e o aparelho físico.
- [ ] Escuta humana, FMVs, vozes EN e SFX por cena: registrar build, assets, entrada e resultado.
- [ ] Explicar a causa exata do hash instável: a hipótese (ordem do `ls` por localidade no `ld -r`) tem suporte indireto (4 builds iguais com `LC_ALL=C`), mas falta a contraprova com `pt_BR`. Não apagar nem substituir o alpha (`~/SA1-Zeebo-alpha-20261125-3cde956.7z` não está nesse caminho em 08/12; localizar).

### B. Legendas e segurança da memória

- [x] **08/12:** janela de 4 linhas em `gen_patch.py` (`MESSAGE_HEIGHT 108`, textura 512×128; a janela cresce para cima a partir da 3ª linha, com 1–2 linhas idênticas ao original; `\n` final ignorado) e ajuste por pixel no gerador (`gen_ptbr._fit_px`, PT/EN/ES): linha acima de 504 px vai para uma linha própria quebrada em palavra, sem mexer nas outras quebras manuais; fala que ainda passa de 4 linhas é re-quebrada. Corpus: PT 30 falas alteradas (EN 18, ES 28), nenhuma com palavras diferentes; máximo de 4 linhas; 0 falas com linha > 512 px fora do resumo. Baseline: `ge3` 311, `ge4` 71, `max_lines` 4, `over_px` 24 (todas de resumo). Custo: +64 KiB de buffer (`.mod` +65.600 B).
- [x] **08/12, verificado em jogo (zeebx, PT-BR, corte do jogo novo em Station Square):** com um `ptbr.ztx` de teste (2.211 entradas curtas trocadas por falas reais de 3 e 4 linhas; `ptbr.ztx` real restaurado, hash `7b7396c9…`), 4 linhas (largura até ~437 px), 3 linhas e a fala mais larga (3 linhas, ~497 px, de x≈70 a x≈567) apareceram inteiras, sem corte em cima, embaixo nem à direita, sem palavra quebrada. A faixa escura tem ~90 px com 3 linhas e ~115 px com 4 (previsto: 88 e 116) e sobe sem sair da tela. Não são diálogos de NPC do jogo normal; o código de janela e desenho é o mesmo. Gates: `hash_ref` IGUAL sem e com o pak PT-BR.
- [x] Corte vertical da 3ª/4ª linha e escrita fora dos limites: corrigidos (janela de 4 linhas + `zbitmap_clip.h`). Paginação de 5/6 linhas: desnecessária neste corpus (após `_fit_px` nenhuma fala passa de 4 linhas); se o corpus crescer, o teste `legend_window_test.py` reprova.
- [ ] Falta: ver 1–2 linhas com o `ptbr.ztx` real sob o código novo (por construção idêntico ao original), diálogos de NPC reais de 3/4 linhas em Station Square/Mystic Ruins/Past, falas temporizadas e por botão, resumo (TAB, 24/58/119 linhas largas), e medir RAM/VRAM no console. Ver `relatorio-legendas-ptbr-2026-12-04.md`.

### C. Texturas e localização

- [ ] O `sa1_tex_en.pak` do build já foi regerado (disco USA, GBIX do JP, sem `AVA_GTITLE0`; o título EN usa o logo JP). Falta instalá-lo (com autorização) e testar pause e menus em EN.
- [ ] Testar no jogo letreiros, tutoriais, Chao Garden/Race e placares, incluindo `ava_fscmn`, `chao_hyouji`, `obj_al_race`; revisar os slots esticados deformados (3 ícones de botão e `tutomsg_sonic_e__s030`, entre os 18 esticados aplicados; ver `texturas-ptbr.md`).

### D. Demos, desempenho e regressão

- [ ] Reproduzir o desvio relatado na demo de Speed Highway e comparar com a mesma versão do Dreamcast/Flycast por amostra e fase de execução: entradas, posição, velocidade, câmera, colisão e RNG. Localizar a primeira divergência antes de modificar física, dados ou gravações.
- [ ] Medir gargalos por cena e build antes de cada otimização, com testes A/B de uma variável e checagem de correção de gameplay. `hash_ref` mede desenho, não equivalência integral. O plano O01–O17 está em `relatorio-oportunidades-otimizacao-2026-12-03.md`, atualmente modificado fora do commit.

### E. Áudio Hi-Fi e distribuição em SD — pesquisa, não entregue

- [ ] Auditar o relatório local `relatorio-qualidade-audio-e-sdcard-2026-12-04.md` contra fontes primárias. Media/channel sharing, custo de CPU, conversão ADX→IMA, privilégios, caminhos e comportamento de ZeeboMCP precisam de comprovação; ausência de strings ou mesma taxa de amostragem não prova compatibilidade nem áudio sem perdas.
- [ ] O orçamento do estudo subestima o pak PT: `2,96 MiB` previstos contra `~9,59 MiB` reais. Mantidas as demais premissas, a projeção sobe para `~614,5–631,0 MiB`; recalcular com os arquivos finais e medir, não apresentar como pacote construído.
- [ ] Antes de propor implementação/instalação, validar layout, limites de NAND, streaming e escrita de saves em ambiente seguro e hardware. `.tmp → Remove → Rename` não é atomicidade garantida: definir recuperação para interrupção entre cada etapa. Não editar firmware, MIF, Z-Wheel ou o cartão sem autorização apropriada.
- [x] (19/12/2026) Layout dividido implementado e validado no zeebx: `install/` ≈23,1 MiB (`mif` de 13.396 B no formato do Zeebo Backup v0.12 — título id 20, ícones 21/23, privilégios `0xFFFF`, dependência `0x0101414E` em `(0x5000,3)` — e `.mod` 23,07 MiB) e `sd/games/sa1/` com os assets; `zfile.c` com fallback local→cartão, `zaudio.c` com `fname` 96 B, `pack_enand.py --layout split-sd`. Falta validar no console físico (leitura de `fs:/card0`, streaming de MP3 do cartão, velocidade); ver `split-sd-e-mif-card0.md`.

### F. Aceitação em Zeebo físico

- [ ] Em build identificada, medir heap livre/total e maior bloco em boot, fases e transições; verificar fragmentação, cache de instrução dos overlays, watchdog e GLES. Roteiro: `checklist-teste-zeebo-fisico.md`.
- [ ] Testar áudio simultâneo, streaming, persistência de VMU/config, Z-Pad/Boomerang, menus e gameplay representativo. Registrar firmware, pacote, logs e fotos; uma maratona no zeebx não demonstra campanha completa no aparelho.
- [ ] Após testes e quando autorizado, preparar distribuição própria, sem arquivos proprietários no Git; manter `sa1n.bmp`, `todo.md`, relatórios e modificações preexistentes conforme sua situação real, e não commitar/push sem pedido.

### G. Débito técnico (registrado em 08/12/2026)

Itens conhecidos que **não** bloqueiam a release atual (`4ecbf924…`, gates verdes, instalada), mas continuam abertos. Cada um diz como fechar e o que o prova.

| # | Item | Como fechar | Evidência de fechamento |
|---|---|---|---|
| D1 | Desvio relatado na demo de Speed Highway | Reproduzir e comparar com o Dreamcast/Flycast por entradas, posição, velocidade, câmera, colisão e RNG; achar a primeira divergência | Quadro e amostra da primeira divergência, causa e correção com A/B |
| D2 | Texturas PT-BR em jogo (letreiros, tutoriais, Chao, placares, slots esticados) | Sequência de teclas até o placar de uma fase curta e cartões de tutorial; captura em resolução cheia | Capturas PT-BR com build, `.ztx` e entrada associados |
| D3 | Legendas: NPC reais de 3/4 linhas, 1–2 linhas sob o código novo, falas temporizadas e por botão, resumo (TAB: 24/58/119 linhas > 512 px PT/EN/ES), RAM/VRAM (+64 KiB) | Capturas em jogo de Station Square/Mystic Ruins/Past; ajuste do resumo à parte | Capturas por caso e medida de RAM no console |
| D4 | Corte seco de ~200 ms aos 79 s do corte inicial (áudio) | Trace de `IMedia` completo (o atual está truncado) e repetição da captura para ver se é determinístico | Causa (troca de cena, emenda de laço ou buffer do emulador) e, se for do port, correção |
| D5 | Áudio: vozes EN (`voice=en`), FMVs, SFX por cena. A escuta humana dos 10 trechos foi feita por Rafael em 08/12: **sem problema percebido** (não cobre o corte de D4, que cai fora dos trechos: 60–84 s do corte) | Capturas com `voice=en` e dos filmes, medidas e escutadas | Novas capturas medidas e escuta registrada |
| D6 | Medir gargalos por cena antes de otimizar (plano O01–O17) | Medição A/B de uma variável por vez; `hash_ref` mede desenho, não gameplay | Tabela por cena e build |
| D7 | `make test` completo desde 04/12 (1.459 OK, 172 pulados); causa dos pulos não investigada | Rodar e listar o que é pulado e por quê | Log novo e lista dos pulos |
| D8 | Hash instável do `sa1g.mod`: causa (`ls` por localidade) sem contraprova | Build com `LC_ALL=pt_BR.UTF-8` removendo o `export` e comparar o carimbo | Dois hashes diferentes com `pt_BR` e iguais com `C` |
| D9 | Orçamento do estudo de áudio Hi-Fi/SD: pak PT previsto em 2,96 MiB, real ~9,59 MiB | Recalcular com os arquivos finais e medir; validar layout, NAND e saves em ambiente seguro antes de propor | Novo orçamento e relatório corrigido |
| D10 | Alpha `~/SA1-Zeebo-alpha-20261125-3cde956.7z` não está no caminho antigo | Rafael localiza; não substituir | Caminho novo registrado |
| D11 | Limpeza: cópia antiga do build no pendrive (`/media/…/sa1_build`) e `build/zeebo/ptbr.ztx.test` | Só com autorização de Rafael | Espaço liberado e `verify_install --strict` ainda rc 0 |

Fora desta lista, por exigirem o aparelho: toda a seção F (Zeebo físico).

