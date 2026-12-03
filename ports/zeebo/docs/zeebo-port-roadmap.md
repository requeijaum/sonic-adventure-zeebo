# Roadmap Canônico — Sonic Adventure 1 no Zeebo

Repositório de trabalho: `requeijaum/sonic-adventure-zeebo`, branch `zeebo-port`
(fork de `reshaped/sonic-adventure`), código do port em `ports/zeebo/`.
Este é o documento canônico de **arquitetura, estado consolidado e riscos**; o diário
detalhado de execução vive em `roadmap-ate-o-titulo.md`, o estado operacional imediato em
`handoff-2026-12-02.md`, as fichas de débito técnico em `relatorio-debito-tecnico-2026-11-26.md`
e as otimizações ranqueadas em `otimizacoes-propostas.md` e
`submenu-features-fases-zmenu-2026-12-02.md`.
Última revisão completa: **2026-12-02 (noite)**.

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
| Memória | Console: heap de **32 MB** por app (carrega o `.mod` + alocações dinâmicas), eNAND compartilhada de **1 GB**, cota recomendada de `64 KB` em `udata/`. `sa1n.mod` atual = **`24.111.052 B` (`22,99 MiB`)** + `~3,03 MiB` dinâmicos medidos (`> 5,9 MiB` de folga no heap de 32 MB) |
| Distribuição | Árvore solta de desenvolvimento (`2.689` arqs fora de `udata/`, `1.524,8 MiB`) e **Pacote enxuto eNAND** (`76` arqs de pacote fora de `udata/`, **`419,02 MiB`**, `-72,5%` em bytes e `-97,2%` em arquivos via `ZPAK` v1 alinhado a `2.048 B`) |
| Validação | `zeebx` standalone + modo de paridade `ZEEBX_CONSOLE_GL=1` (`ZeebxTeam/zeebx-emu#139`), `host-selftest` no CI, `CHECK_GAME=1` (`2.591` quadros) e `hash_ref` determinístico |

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

## 5. Backlog Ativo / Débito Técnico Mapeado (`T19–T26`, 02/12/2026)

1. **`T19` (Crítica — Bug de crash):** falar com qualquer NPC ou esfera da Tikal em Mystic Ruins
   (`adv02`) ou Past (`adv03`) crasha em todos os idiomas porque `zrebase.c:28-29` fixa
   `field_messages` em `ZDC(0x0cb48000)` (`adv00`), enquanto `mr_mes_*.bin` e `past_mes_*.bin`
   usam base `0x0cb4a000` (`+8 KB`); além disso, `zgdfs_relocate` (`zgdfs.c:532-542`) varre
   palavras de 4 B no texto Shift-JIS e corrompe caracteres terminados em `0x0c`/`0x8c`.
2. **`T21` (Alta — Bug de debug, aguarda autorização):** o atalho `L+R+Cima` (3 s) durante uma
   partida ativa chama `zgame_reset()` (`zthreads.c:359-368, 442-453`) sem limpar `contexts[0..31]`,
   canais de `zaudio` nem ponteiros estáticos de tasks em `.bss`, causando `invalid access to
   0x00000006` (`task_create == NULL` em `beach_act_start`) ao entrar na próxima fase.
3. **`T20` (Alta — Performance global de colisão):** em `Sonic Adventure 1 (Zeebo eNAND).log`
   (`689,3 s`), `Emerald Coast 1-1` teve `867` quedas para 20 FPS (`Step = 14,7 ms`) porque:
   (a) `16` funções de colisão/vetores (`polygon_find_floor`, `polygon_find_heights`,
   `matrix_calc_point`, `vector_*`, `point_distance*`, `angle_arc_tan2`) ainda caem na emulação
   SH-4 de `asm.o` (`f__*`), e (b) `polygon_sweep` (`src/collision/polygon.c:3593-3861`) chama
   `acosf` + `atan2f` + `njRotateX/Y` + `4× njCalcPoint` em cada triângulo candidato antes de
   testar a distância escalar ao plano.
4. **`T24` (Alta — Emulação SH-4 → ASM ARM1136EJ-S):** `45` dos `94` wrappers `W` de `asm.o` em
   `sa1g.elf` (`0x0004f8dc..0x00052fbc`) ainda saltam para `f__*`. Ranquear por ciclos e migrar
   os núcleos críticos (incluindo `sa_ftrv`/`njCalcPoint`/`matrix_calc_point`/`vector_inner_product*`/
   `polygon_find_*`) para ASM ARMv6/DSP (`SMULL`/`SMLAL`, `SMMUL`/`SMMLA`, `CLZ`, `0` VFP).
5. **`T25` (Alta — LOD lógico de IAs secundárias):** a IA acompanhante do Tails (`src/player/npc.c`
   + `tails_step` = `54.098 ms` self, `1,735 ms/call` > `sonic_step` `1,664 ms/call`) duplica
   `world_collect_near_players` e `footprints_run` mesmo fora da tela ou em `NPC_WAIT`/`NPC_HIDDEN`.
   Auditar e decimar junto `race.c`, `rival*.c`, `amy_bird.c`, `fish.c`, `animal.c` (`1,086 ms/call`)
   e badniks distantes (`amenbo.c` `2,300 ms/call`), sempre sob `!demo_playing`.
6. **`T26` (Média/Alta — Sub-Menu `EFEITOS DE FASE & CPU` no `zmenu` `L+R+Baixo`):** auditoria
   completa dos `41` diretórios de `modules/` documentada em
   `docs/submenu-features-fases-zmenu-2026-12-02.md`, especificando `menu_page = 1` em `zhud.c`
   com `8` toggles persistidos em `udata/gfx.cfg` (`footprints`, `partner_ai`, `flora_fauna`,
   `weather`, `crowds`, `mirrors_water`, `shadows`, `fx_glare`) e todas as guardas de gameplay.
7. **`T22` e `T23` (Opcionais de localização):** `T22` = vozes em inglês (`voice=jp|en`, `~42,5 MiB`)
   + texturas ocidentais de menu (`sa1_tex_en.pak`, `~8 MiB`, já que os menus principais são PVR/PVM
   e seguem em JP); `T23` = realinhar o resumo de E-102 em `en.ztx`/`es.ztx` (deslocado 1 slot no
   próprio disco USA) e tratar `1` slot em branco (`0x66224e9ed05692b9`) em `en.ztx`.
8. **Validação em hardware físico Zeebo (`M10` externo):** pendente de execução na placa real
   (orçamento efetivo de heap BREW com outros serviços residentes, `IMemCache1` Harvard, EFS2 real
   com containers `.pak`, watchdog cooperativo em loads longos e `MIRRORED_REPEAT`).

---

## 6. Riscos Remanescentes e Mitigação

| Risco | Impacto | Mitigação Atual |
|---|---|---|
| Heap real de 32 MB no console vs 64 MB no `zeebx` | falha de carga ou `MALLOC` nulo | `sa1n.mod` reduzido a `22,99 MiB` + `~3,03 MiB` dinâmicos (`~26,0 MiB` totais, `> 5,9 MiB` de margem); `mcache` e `scache` em buffers estáticos de teto fixo |
| CPU ARM11 sem VFP em fases abertas (`stg01` `1-1`, `stg02` `2-0`) | quedas de 30 para 20 FPS | atacar `T20` (`polygon_find_*` fora de `asm.o` + pré-rejeito escalar em `polygon_sweep`), `T24` (ASM ARMv6/DSP), `T25` (LOD da IA do Tails) e `T26` (sub-menu de features por fase) |
| Divergência de determinismo nas demos attract ao otimizar física/IA | quebra de `estado_hash.ref` ou desincronização de `K_*.bin` | toda poda lógica (`T25`/`T26`) desligada quando `demo_playing != 0`; toda troca matemática (`T20`/`T24`) exigindo paridade no `host-selftest` e `hash_ref: IGUAL` |
| Cota de `64 KB` em `udata/` no Zeebo físico | falha ao salvar VMU/config | `udata/gfx.cfg` tem `~180–220 B`; cartões VMU cabem em `11,8..28,2 KB`; `tprof.log` só grava em arquivo quando pedido explicitamente com `prof=1L` |
| Licença e higiene de repositório | vazamento de ROM ou caminhos locais | `0` bytes de disco JP/USA no git; `-ffile-prefix-map` verificado (`0` ocorrências de `/home/` ou usuário nos binários) |
