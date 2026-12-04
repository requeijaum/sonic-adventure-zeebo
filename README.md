# Sonic Adventure — Zeebo Port

Port nativo em ARM32 do **Sonic Adventure** (1998) para o console brasileiro **Zeebo** (Qualcomm `MSM7201A` / BREW 4.0.2 / ARM1136EJ-S sem VFP / Adreno 130 OpenGL ES 1.0-CM), construído diretamente sobre a descompilação completa 1:1 da edição japonesa de varejo do Dreamcast (`HDR-0001`, v1.007).

Nenhum arquivo do disco original (`.GDROM`, `.BIN`, `.PRS`, `.PVM`, `.ADX`, `.SFD`) faz parte deste repositório — o usuário fornece sua própria cópia legítima do jogo para extração local dos ativos.

---

## Visão Geral e Estado Atual

O jogo inteiro compila para código nativo ARMv6 soft-float (`sa1g.mod` / `sa1n.mod` + **249 overlays dinâmicos `.ovl`**), com **`752 de 752` objetos**, **`0` símbolos indefinidos**, **`0` duplicatas** e **`0` instruções de ponto flutuante de hardware VFP** (verificado a cada build por `ports/zeebo/tools/novfp.sh`):

- **Campanha 100% jogável de ponta a ponta:** todas as 6 histórias (Sonic, Tails, Knuckles, Amy, Big, E-102 Gamma) + Super Sonic, 10 estágios de ação, 6 Adventure Fields (Station Square, Mystic Ruins, Egg Carrier e Past), todos os chefes, minigames (Sky Chase, Twinkle Circuit, Sand Hill, Hedgehog Hammer), Chao Gardens / Chao Race e as **204 cutscenes de história** + **10 FMVs Sofdec**.
- **Distribuição enxuta para a eNAND de 1 GB (`ZPAK` v1):** `ports/zeebo/tools/pack_enand.py` reduz os `1.524,4 MiB` (`2.677` arquivos soltos do GD-ROM) para **`419,04 MiB` em `76` arquivos** no pacote base (`-72,5%` em tamanho e `-97,2%` em entradas EFS2) — ou **`467,05 MiB` em `79` arquivos** incluindo também as vozes e texturas ocidentais em inglês (`T22`) —, mantendo folga superior a **5,9 MiB livres** dentro do heap de **32 MB** por aplicativo do Zeebo (`sa1n.mod` = `24.132.716 B` / `23,01 MiB`, sha256 `d00f326b226aca0f…`).
- **Localização multi-idioma ao vivo (`ZLOC` v1 + `T22`/`T23`):** textos de diálogos, cutscenes, resumos de história, esferas da Tikal, dicas de Chao Race, NPCs de campo e menus de sistema em **Português Brasileiro** (`ptbr.ztx`, `3.040` entradas), **Inglês** (`en.ztx`, `3.009`), **Espanhol** (`es.ztx`, `3.008`) e **Japonês original**, trocados instantaneamente em RAM sem reiniciar a partida, com compositor tipográfico `24×24` em tempo real (`¡`, `¿`, `º`, `ª`, `°`, `ß`, acentos latinos) + opção ao vivo **`voice=jp|en`** para alternar entre dublagem/menus japoneses e dublagem em inglês (`event_adx_en.zva` + `sa1_sfx_en.pak`) com texturas ocidentais de menu/HUD (`sa1_tex_en.pak`).

---

## Especificações do Alvo (Hardware Zeebo)

| Componente | Especificação / Orçamento no Port |
|---|---|
| **SoC / CPU** | Qualcomm `MSM7201A` — **ARM1136EJ-S** @ 528 MHz (`ARMv6` + multiplicador DSP `SMULL`/`SMLAL`/`SMMUL`/`CLZ`), **sem coprocessador VFP/NEON** (`-mfloat-abi=soft`, `0` instruções VFP) |
| **GPU** | **Adreno 130** (ATI Imageon 3D) — **OpenGL ES 1.0 Common-Lite/Common** (`GL_FIXED` 16.16 T&L em hardware, `GL_PALETTE8/4_*_OES`, `GL_IBM_texture_mirrored_repeat`, VBO estático via `eglGetProcAddress`; `AEEIID_GLES11 = NULL` no console físico) |
| **Sistema / SDK** | Qualcomm **BREW 4.0.2**, Zeebo SDK 1.2.4, sincronização de I-cache/D-cache de overlays via `IMemCache1` (`0x0106e415`) |
| **Memória RAM** | Heap de **32 MB** por módulo BREW (`sa1n.mod` = `24.132.716 B` / `23,01 MiB` + `~3,03 MiB` dinâmicos -> **`> 5,9 MiB` livres**) |
| **Armazenamento** | eNAND flash compartilhada de **1 GB** (`419,04 MiB` base JP ou `467,04 MiB` dual-audio JP+EN no pacote `ZPAK` v1; saves `sa1vmu*.bin` e `gfx.cfg` em `udata/`) |
| **Áudio e Vídeo** | `IMedia` sobre DSP **QDSP-5** (BGM em MP3 joint-stereo com loop exato, vozes em IMA ADPCM `16 kHz` `.zva` com lip-sync, `113` bancos SFX deduplicados em `ZSF2` `14 kHz`) + FMVs MPEG-1 `320×240` `30 fps` (`pl_mpeg`, `0` quadros perdidos) |
| **Controles** | Gamepad **Z-Pad**, sensor de movimento **Boomerang** (`IHID` VID/PID `0x15a2:0x0003`), controles USB HID (até **2 controles simultâneos** com hot-plug) e teclado no emulador |

---

## Arquitetura e Recursos Exclusivos da Edição Zeebo

### 1. Renderizador 3D Adreno 130 (`zlive.c`, `zstrip.c`, `ztexture.c`, `assets/pvr.c`)
- **Hardware T&L em ponto fixo (`GL_FIXED`):** submissão direta de malhas Ninja (`BASIC` e `CHUNK`) com cache `scache` de `768 KB` promovido a **VBO estático** na VRAM para geometria de cenário (`WORLD_LAND`) e espelho completo de estado GL (eliminando ~1,9 milhão de chamadas redundantes por corrida de 100 s).
- **Decodificador PVR nativo de 16 bpp + Aritmética Tesseral Morton Z-order:** decodifica texturas twiddled quadradas e retangulares diretamente em `RGB565`/`RGBA5551`/`RGBA4444` (com fast-path zero-copy para PVRs retangulares) ou em texturas paletizadas comprimidas `GL_PALETTE8/4_*_OES` (`8 bpp` / `4 bpp`).
- **Iluminação *Lantern Engine* do Dreamcast:** cálculo 100% inteiro das paletas especulares e difusas originais (`PL_*.bin` / `SL_*.bin`), selecionável ao vivo.
- **Modos de Escala e *PS1 Mode*:** suporte simultâneo a `dynres` (`EGL_QUALCOMM_surface_scale` `320×240`), sub-resolução 3D `res3d` mantendo HUD e textos nítidos em `640×480`, `GL_NEAREST`, *Fast-Alpha* 1-bit e *GTE Vertex Wobble* estilo PlayStation 1 sem distorcer o terreno.

### 2. Matemática ARM1136EJ-S sem VFP, Colisão Nativa e Overlays Seguros (`zarm11_asm.h`, `zfpu.c`, `softfloat.c`, `zmotion.h`, `zgdfs.c`)
- **`89 de 94` pontos de entrada de `asm.o` convertidos para C/ASM ARMv6/DSP nativo** (`UXTB16`, `SMULBB`/`SMULTT`, `SMULL`/`SMLAL`, `CLZ`), incluindo `polygon_find_floor`/`polygon_find_heights`, pré-rejeito escalar em `polygon_sweep` (`-31,0%` instruções totais de CPU em Emerald Coast mantendo `hash_ref: IGUAL`), `sqrtf` IEEE-754 bit-exata e `rsqrtf` inteira (`UMULL` + LUT `Q16` + Newton-Raphson) e interpolação esquelética em ponto fixo `Q16`.
- **Sistema de 249 Overlays `.ovl` (`OVL3`/`OVL4`):** relocação compacta em tempo de carga com verificação de carimbo SHA-256 (`zovl_build_stamp`) entre `sa1n.mod` e `.ovl`, deduplicação automática de símbolos (`gen_dups.py`) e relocação estrutural segura de tabelas de diálogo `field_messages` (`zfield_mes.h`).

### 3. Melhorias de Qualidade de Vida (QoL) e Escalonamento de CPU
- **Menu de Configuração ao Vivo de 2 Páginas (`zmenu`):** `29` parâmetros persistidos em `udata/gfx.cfg` e aplicados instantaneamente sem reiniciar a partida (`L`/`R` alterna entre a Página 1/2 de Gráficos/Áudio/QoL e a Página 2/2 **`EFEITOS DE FASE & CPU`**, com controle granular de `footprints`, `partner_ai` LOD da IA do Tails, `flora_fauna`, `weather`, `crowds`, `mirrors_water`, `shadows` e `fx_glare`, além de `PADRAO DC`, `MODO PS1 + HUD 480P` e `TURBO 240P`).
- **Super Sonic nas Fases de Ação (`supersonic=0|1|2`):** transformação ao apertar Ação (`B`/`X`) no ar com `50+` anéis (ou sempre ativo), com física acelerada, aura dourada pulsante e música tema.
- **8 DLCs Oficiais de 1999 Embutidos (`dlc=0..8`):** eventos sazonais do Dreamcast (Natal `509`, Halloween `505`, Samba GP `511`, Y2K `510`, US Launch `501` e missões `504`/`506`/`508`) ativáveis sobre qualquer save sem precisar de arquivos externos na VMU.
- **Tela LCD da VMU em Picture-in-Picture (`vmu=0..3`):** exibe os ícones animados `48×32`, Chao e minigames da VMU ao vivo no canto da tela (clássico, backlit verde ou 3×).
- **Co-op 2 Jogadores com Tails:** conectar um 2º controle USB/HID habilita imediatamente o controle do Tails pelo Jogador 2 nas fases do Sonic.
- **Câmera Livre 360° (`freecam=1|2|0`), Widescreen `16:9` (`wide=0|1`), Split-Frame `60 FPS` (`fps=30|60`) e Skip Universal de Cutscenes/FMVs (`Start`).**

---

## Atalhos em Jogo e Controles

| Combinação (Controle 1 ou Teclado) | Função |
|---|---|
| **Segurar `L + R + Baixo` por 3 s** (ou tecla `*`) | Abre/fecha o **Menu de Configuração ao Vivo (`zmenu`)** sobre a partida (`B`/`Start` salva em `udata/gfx.cfg`; `X` cancela) |
| **Segurar `L + R + Esquerda` por 1 s** (ou tecla `#`) | Alterna páginas do **Profiler HUD** em tempo real (FPS, tempos de CPU/3D, VSyncs e top tasks) |
| **Segurar `L + R + Cima` por 3 s** | Sai de qualquer modo/fase de forma limpa direto para o **Seletor de Fases de Debug** (84 entradas) |
| **`Start`** durante FMVs ou cutscenes | Pula qualquer vídeo ou cena de história executando as flags do roteiro |
| **Analógico Direito (`RX` / `RY`)** | Gira e inclina a câmera livre 360° (com colisão contra paredes) |
| **Teclado no `zeebx` (`ports/zeebo/play.sh`)** | `Setas` = direcional · `Z` = A · `X`/`Espaço` = B · `C` = X · `V` = Y · `Enter` = Start · `*` = Menu · `#` = Profiler |

---

## Build

Os scripts do port ficam em `ports/zeebo/` e os artefatos gerados saem em `build/zeebo/`.

### Pré-requisitos
- Toolchain ARM bare-metal (`arm-none-eabi-gcc`, `arm-none-eabi-ld`, `arm-none-eabi-nm`, `arm-none-eabi-objdump`), `gcc`/`g++` host, `python3`, `make` (GNU Make >= 4.3) e `wine` (para `elf2mod.exe` do SDK BREW).
- SDK BREW/Zeebo apontado por `VENDOR=` (padrão `../zeebo_demoscene/vendor`) e cabeçalhos `SH4ZAM` em `tools/sh4zam` (`make tools/sh4zam/fetched.txt`).
- Emulador `zeebx` configurado em `ports/zeebo/tools/env.sh` (copie `ports/zeebo/tools/env.sh.example` e ajuste os caminhos locais).
- Cópia própria do disco japonês original **Dreamcast `HDR-0001` v1.007** em `orig/` (usada uma vez para gerar `build/gen/` e estagiar os dados do disco em `build/zeebo/` via `ports/zeebo/tools/stage_disc.sh`, `adx2media.py` e `sfx_render`). Opcionalmente, o disco **USA Rev A** pode ser apontado localmente para regenerar os dicionários `.ztx` a partir das traduções oficiais EN/ES (`ports/zeebo/tools/gen_ptbr.py`, que inclui fallback autônomo versionado em `ptbr_dialog.json` + `summary_pt.json`).

### Compilação, Gates de Qualidade e Empacotamento

```sh
# 1. Build de release do Zeebo (fluxo normal de título + áudio QDSP-5 habilitado)
env -u DEBUG_TITLE AUDIO=1 LC_ALL=C ports/zeebo/tools/build.sh

# 2. Suíte de testes de host e gates determinísticos (0 instruções VFP, paridade GL e boot completo)
make -C ports/zeebo host-selftest
ports/zeebo/tools/novfp.sh build/zeebo/sa1g.elf
CHECK_GAME=1 ports/zeebo/check.sh

# Gate de referência visual de 100 s (exige carimbo DEBUG_TITLE=0; refazer build normal em seguida)
AUDIO=1 LC_ALL=C ports/zeebo/tools/build.sh DEBUG_TITLE=0
ports/zeebo/tools/hash_ref.sh check
env -u DEBUG_TITLE AUDIO=1 LC_ALL=C ports/zeebo/tools/build.sh

# 3. Opcional: extrair vozes em inglês e texturas ocidentais de menu do disco USA Rev A local
python3 ports/zeebo/tools/extract_en_assets.py --jobs 8

# 4. Instalar na pasta de ROMs do zeebx (árvore solta de desenvolvimento)
ports/zeebo/tools/release.sh

# 5. Gerar o pacote enxuto (~419 MiB JP ou ~467 MiB JP+EN) para a eNAND de 1 GB (containers ZPAK v1 + ZSF2 + FMVs 240p)
python3 ports/zeebo/tools/pack_enand.py \
  "$HOME/zeebo-roms-fullset/Sonic Adventure 1 (Zeebo Port)/mod/199258115" \
  "$HOME/zeebo-roms-fullset/Sonic Adventure 1 (Zeebo eNAND)"

# Atualização rápida (< 1 s) do pacote eNAND após recompilar código, .ovl ou .ztx:
python3 ports/zeebo/tools/pack_enand.py \
  "$HOME/zeebo-roms-fullset/Sonic Adventure 1 (Zeebo Port)/mod/199258115" \
  "$HOME/zeebo-roms-fullset/Sonic Adventure 1 (Zeebo eNAND)" --sync-code

# 5. Jogar em janela interativa no zeebx
ports/zeebo/play.sh
```

---

## Estrutura do Repositório e Documentação

```text
ports/zeebo/          Port nativo do Zeebo (applet BREW, GLES 1.0, áudio IMedia, VFS ZPAK, ZLOC, HID, overlays)
  assets/             Decodificadores PVR (16 bpp direto, Morton Z-order, PALETTE4/8), PVM e PRS
  ninja/              Implementações ARM/C dos kernels de modelo, iluminação, matrizes e auto-testes (selftest)
  platform/           Inicialização EGL/GLES sobre BREW, superfície escalável e mini-libc freestanding
  tools/              Pipeline de build (build.sh, gen_ovl.py, gen_patch.py, pack_enand.py, gen_ptbr.py) e gates
  docs/               Roadmaps, handoffs, auditorias de hardware/GL e relatórios técnicos do port Zeebo
src/                  Código-fonte descompilado do executável principal (1ST_READ.BIN)
modules/              Estágios de ação, chefes, Adventure Fields, Chao Gardens, menus e player de vídeo
events/               As 204 cenas de história (EV*) e rotinas compartilhadas de cutscenes
sdk/                  Bibliotecas Katana / Ninja / Shinobi descompiladas
engine/               Camada portável e referências matemáticas/C do projeto base
config/               Mapas de símbolos, splits e tabelas dos 247 binários originais
```

Documentação técnica detalhada do port em [`ports/zeebo/README.md`](ports/zeebo/README.md) e [`ports/zeebo/docs/`](ports/zeebo/docs/):
- [`ports/zeebo/docs/zeebo-port-roadmap.md`](ports/zeebo/docs/zeebo-port-roadmap.md) — Arquitetura canônica, orçamento de hardware e marcos entregues.
- [`ports/zeebo/docs/roadmap-ate-o-titulo.md`](ports/zeebo/docs/roadmap-ate-o-titulo.md) — Histórico completo de engenharia, benchmarks e backlog (`T19–T26`).
- [`ports/zeebo/docs/handoff-2026-12-02.md`](ports/zeebo/docs/handoff-2026-12-02.md) — Estado da release, hashes e pipeline de localização `ZLOC`.
- [`ports/zeebo/docs/apis-graficas-zeebo-2026-11-25.md`](ports/zeebo/docs/apis-graficas-zeebo-2026-11-25.md) — Limites verificados da Adreno 130 / OpenGL ES 1.0 no Zeebo real.

---

<details>
<summary><strong>Base Upstream — Cobertura da Descompilação Dreamcast (HDR-0001 v1.007)</strong></summary>

Este port é construído sobre a descompilação completa byte-a-byte de *Sonic Adventure* (`HDR-0001`, v1.007) por [reshaped/sonic-adventure](https://github.com/reshaped/sonic-adventure). Os alvos originais do upstream (`make`, `make check`, `make dc`, `make pc`) permanecem preservados e documentados em [`TOOLCHAIN.md`](TOOLCHAIN.md), [`PORTS.md`](PORTS.md), [`ENGINE.md`](ENGINE.md) e [`TAGS.md`](TAGS.md).

<!-- progress -->
**100% of the game's code builds from source, byte for byte.**

| | Binaries | Code bytes | C\* | Assembly |
|---|---:|---:|---:|---:|
| Main executable | 1 | 1,090,074 | 95.5% | 4.5% |
| SDK libraries | | 779,826 | 89.4% | 10.6% |
| Stages | 15 | 1,100,478 | 100.0% | 0% |
| Bosses | 11 | 331,606 | 100.0% | 0% |
| Fields and Chao | 12 | 507,358 | 99.9% | 0.1% |
| Events | 204 | 1,947,476 | 100.0% | 0% |
| Menus and system | 4 | 63,640 | 99.9% | 0.1% |
| **All** | **247** | **5,820,458** | **97.7%** | **2.3%** |

*\*SHC's assembly for 14 of the C sources matches once [shckit](https://github.com/reshaped/shckit) patches it ([Patched R10](TOOLCHAIN.md#patched-r10)). [Accounting](TOOLCHAIN.md#accounting) explains the percentages.*

Most of the assembly was handwritten in the original, not compiled from C. Compiler analysis and original symbol names already provide [evidence](TAGS.md#assembly) of handwritten origins for 62.4% of its instructions and data.
<!-- /progress -->

### 16:9

No port Zeebo (`wide=1` no `zmenu` / `udata/gfx.cfg`) e nos backends Dreamcast/PC ([16:9](ENGINE.md#169)), o modo `16:9` alarga o frustum em um terço mantendo a superfície em `640×480` (com demos attract preservadas em `4:3`).

### The readout

No port Zeebo, o **Profiler HUD** (`L + R + Esquerda` por 1 s ou `#`) exibe FPS, tempos de CPU/3D, VSyncs e top tasks; nos backends Dreamcast/PC ([The readout](ENGINE.md#the-readout)), o mostrador exibe quadros por segundo, tempos por passo e contadores de cache.

</details>

---

## Créditos e Licença

- **Descompilação Dreamcast Base:** [reshaped/sonic-adventure](https://github.com/reshaped/sonic-adventure), com agradecimentos a [wibo](https://github.com/decompals/wibo), [decomp.me](https://decomp.me), [SH4ZAM](https://github.com/gyrovorbis/sh4zam) (Falco Girgis), [sh4_fpu_approx.h](https://gist.github.com/skmp/4bd7b38149fc455978b5104201573236) (skmp) e emulação AICA do [MAME](https://github.com/mamedev/mame).
- **Ecossistema Zeebo:** validado no emulador [`zeebx-emu`](https://github.com/ZeebxTeam/zeebx-emu).
- **Licença:** os arquivos de infraestrutura de build (`Makefile`, `dc.mk`, `config/*.mk`) e os diretórios `engine/`, `tools/` e `tests/` seguem sob a [licença MIT](tools/LICENSE), exceto onde indicado no próprio arquivo. O restante do código descompilado não possui licença própria.

Este projeto é um trabalho independente de preservação e engenharia reversa e não possui qualquer vínculo ou endosso da SEGA ou da Qualcomm/Tectoy.
