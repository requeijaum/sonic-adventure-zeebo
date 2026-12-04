# Roadmap Canônico — Sonic Adventure 1 no Zeebo

Repositório de trabalho: `requeijaum/sonic-adventure-zeebo`, branch `zeebo-port`
(fork de `reshaped/sonic-adventure`), código do port em `ports/zeebo/`.
Este é o documento canônico de **arquitetura, estado consolidado e riscos**; o diário
detalhado de execução vive em `roadmap-ate-o-titulo.md`, o estado operacional imediato em
`handoff-2026-12-02.md`, as fichas de débito técnico em `relatorio-debito-tecnico-2026-11-26.md`
e as otimizações ranqueadas em `otimizacoes-propostas.md` e
`submenu-features-fases-zmenu-2026-12-02.md`.
Última revisão completa: **2026-12-03 (`T19–T26` concluídos e auditados)**.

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

## 2. Alvo técnico (fatos verificados)

| Item | Valor |
|---|---|
| CPU | ARM1136EJ-S (`MSM7201A`, ARMv6 + multiplicador DSP de 1 ciclo `SMULL`/`SMLAL`/`SMMUL`/`CLZ`), **sem VFP/NEON** (`0` instruções VFP exigidas pelo gate `novfp.sh`) |
| GPU | Adreno 130 (Imageon 3D): **GLES 1.0 core** + extensões Qualcomm/OES (`AEEIID_GLES11 = NULL` no console real, confirmado nos dumps 2–4; VBO via `eglGetProcAddress`, paletas `GL_PALETTE8/4_*_OES`, `MIRRORED_REPEAT`, `0` bits de stencil) |
| OS / API | BREW 4.0.2, Zeebo SDK 1.2.4, `IMemCache1` (`0x0106e415`) para flush D-cache + invalidate I-cache em overlays ARM |
| Tela | `640×480` nativa (com suporte ao vivo a `dynres` via `EGL_QUALCOMM_surface_scale`, `res3d` com HUD 480p nítido e Widescreen `16:9` anamórfico) |
| Memória | Console: heap de **32 MB** por app (carrega o `.mod` + alocações dinâmicas), eNAND compartilhada de **1 GB**, cota recomendada de `64 KB` em `udata/`. `sa1n.mod` atual = **`24.132.716 B` (`23,01 MiB`, sha256 `d00f326b226aca0f…`, stamp `0x17ed0f8c`)** + `~3,03 MiB` dinâmicos medidos (`> 5,9 MiB` de folga no heap de 32 MB) |
| Distribuição | Árvore solta de desenvolvimento (`2.681` arqs instalados) e **Pacote enxuto eNAND** (`76` arqs base JP = **`419,04 MiB`**, ou `79` arqs dual-audio JP+EN = **`467,05 MiB`** com `sa1_tex_en.pak` `1,89 MiB` + `sa1_sfx_en.pak` `9,82 MiB` + `event_adx_en.zva` `36,30 MiB`) |
| Validação | `zeebx` standalone + modo de paridade `ZEEBX_CONSOLE_GL=1` (`ZeebxTeam/zeebx-emu#139`), `host-selftest` no CI (`55` asserções OK), `CHECK_GAME=1` (`2.612` quadros, `0` armadilhas), `hash_ref: IGUAL` hermético (`XDG_CONFIG_HOME` isolado) e **Maratona eNAND de `952 s` (`34.691` quadros, `+31,0%` sobre o baseline, `0` faults)** |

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
  |-- Localização ZLOC v1 (zloc.c + gen_ptbr.py): FNV-1a 64 bits em RAM (PT-BR 3.030, EN 3.021,
  |     ES 3.020, JP original) + compositor UTF-8 acentuado 24x24 em tempo real
  +-- HUD Profiler & zmenu ao vivo (zhud.c): L+R+Esquerda (profiler CPU/GPU/tasks) e L+R+Baixo
        (22 linhas, 20 chaves em udata/gfx.cfg aplicadas sem reset)
```

---

## 4. Marcos Concluídos (`M0–M10`, `O1–O5`, `P1–P5`, `M1–M4 Math`, `QoL 1–7`, `R1`)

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
6. **Validação em hardware físico Zeebo (`M10` externo):** única etapa externa pendente (execução na
   placa física: orçamento efetivo de heap BREW com serviços residentes, `IMemCache1` Harvard, EFS2
   real com containers `.pak`, watchdog cooperativo e `MIRRORED_REPEAT`).

---

## 6. Riscos Remanescentes e Mitigação

| Risco | Impacto | Mitigação Atual |
|---|---|---|
| Heap real de 32 MB no console vs 64 MB no `zeebx` | falha de carga ou `MALLOC` nulo | `sa1n.mod` reduzido a `22,99 MiB` + `~3,03 MiB` dinâmicos (`~26,0 MiB` totais, `> 5,9 MiB` de margem); `mcache` e `scache` em buffers estáticos de teto fixo |
| CPU ARM11 sem VFP em fases abertas (`stg01` `1-1`, `stg02` `2-0`) | quedas de 30 para 20 FPS | atacar `T20` (`polygon_find_*` fora de `asm.o` + pré-rejeito escalar em `polygon_sweep`), `T24` (ASM ARMv6/DSP), `T25` (LOD da IA do Tails) e `T26` (sub-menu de features por fase) |
| Divergência de determinismo nas demos attract ao otimizar física/IA | quebra de `estado_hash.ref` ou desincronização de `K_*.bin` | toda poda lógica (`T25`/`T26`) desligada quando `demo_playing != 0`; toda troca matemática (`T20`/`T24`) exigindo paridade no `host-selftest` e `hash_ref: IGUAL` |
| Cota de `64 KB` em `udata/` no Zeebo físico | falha ao salvar VMU/config | `udata/gfx.cfg` tem `~180–220 B`; cartões VMU cabem em `11,8..28,2 KB`; `tprof.log` só grava em arquivo quando pedido explicitamente com `prof=1L` |
| Licença e higiene de repositório | vazamento de ROM ou caminhos locais | `0` bytes de disco JP/USA no git; `-ffile-prefix-map` verificado (`0` ocorrências de `/home/` ou usuário nos binários) |
