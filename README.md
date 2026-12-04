# Sonic Adventure — Zeebo Port

Port nativo em ARM32 do **Sonic Adventure** (1998) para o console brasileiro **Zeebo** (Qualcomm `MSM7201A` / BREW 4.0.2 / ARM1136EJ-S sem VFP / Adreno 130 OpenGL ES 1.0-CM), construído diretamente sobre a descompilação completa 1:1 da edição japonesa de varejo do Dreamcast (`HDR-0001`, v1.007).

Nenhum arquivo do disco original (`.GDROM`, `.BIN`, `.PRS`, `.PVM`, `.ADX`, `.SFD`) faz parte deste repositório — o usuário fornece sua própria cópia legítima do jogo para extração local dos ativos.

---

## Visão Geral e Estado Atual

O jogo inteiro compila para código nativo ARMv6 soft-float (`sa1g.mod` / `sa1n.mod` + **249 overlays dinâmicos `.ovl`**), com **`752 de 752` objetos**, **`0` símbolos indefinidos**, **`0` duplicatas** e **`0` instruções de ponto flutuante de hardware VFP** (verificado a cada build por `ports/zeebo/tools/novfp.sh`):

- **Conteúdo coberto pelo port:** as 6 histórias (Sonic, Tails, Knuckles, Amy, Big, E-102 Gamma) + Super Sonic, 10 estágios de ação, 6 Adventure Fields (Station Square, Mystic Ruins, Egg Carrier e Past), os chefes, minigames (Sky Chase, Twinkle Circuit, Sand Hill, Hedgehog Hammer), Chao Gardens / Chao Race, as **204 cutscenes de história** e **10 FMVs Sofdec**. Tudo isso roda no emulador `zeebx`; **a campanha ainda não foi validada de ponta a ponta no Zeebo físico** (ver *Estado de verificação*).
- **Distribuição enxuta para a eNAND de 1 GB (`ZPAK` v1):** `ports/zeebo/tools/pack_enand.py` reduz os `1.524,4 MiB` (`2.677` arquivos soltos do GD-ROM) para **`419,04 MiB` em `76` arquivos** no pacote base (`-72,5%` em tamanho e `-97,2%` em entradas EFS2) — ou **`467,05 MiB` em `79` arquivos** incluindo também as vozes e texturas ocidentais em inglês (`T22`) —, com o módulo em ~`23,0 MiB` (`24,1 MB`) para um heap de referência de **32 MB** por aplicativo do Zeebo. **A folga real de memória no aparelho ainda não foi medida:** o tamanho do `.mod` e as medidas do `zeebx` (heap de 64 MiB) não a provam; o roteiro de medição está em [`ports/zeebo/docs/checklist-teste-zeebo-fisico.md`](ports/zeebo/docs/checklist-teste-zeebo-fisico.md).
- **Localização multi-idioma ao vivo (`ZLOC` v1 + `T22`/`T23`):** textos de diálogos, cutscenes, resumos de história, esferas da Tikal, dicas de Chao Race, NPCs de campo e menus de sistema em **Português Brasileiro** (`ptbr.ztx`, `3.040` entradas), **Inglês** (`en.ztx`, `3.009`), **Espanhol** (`es.ztx`, `3.008`) e **Japonês original**, trocados instantaneamente em RAM sem reiniciar a partida, com compositor tipográfico `24×24` em tempo real (`¡`, `¿`, `º`, `ª`, `°`, `ß`, acentos latinos) + opção ao vivo **`voice=jp|en`** para alternar entre a dublagem japonesa e a inglesa (`event_adx_en.zva` + `sa1_sfx_en.pak`).
- **Texturas de menu/HUD/tutoriais em PT-BR (`textures=auto|jp|en|pt`):** `sa1_tex_ptbr.pak` (`~9,6 MiB`, 106 containers, 356 slots traduzidos, o resto cai para EN ou JP) e `sa1_tex_en.pak` (32 containers), escolhidos pelo seletor `PACOTE TEXTURAS` do `zmenu` independentemente da voz. O título (`AVA_GTITLE0`) fica fora dos dois paks porque o logo EN corrompia o título com o código JP. Detalhes, slots esticados e limites em [`ports/zeebo/docs/texturas-ptbr.md`](ports/zeebo/docs/texturas-ptbr.md).
- **Estado de verificação (04/12/2026):** `make lint` e `make test` (1.459 testes) passam; `AUDIO=1 CHECK_GAME=1 ports/zeebo/check.sh` passa no `zeebx` (752/752 objetos, 0 indefinidos, 0 VFP, gates de desenho iguais às referências sem e com o pak PT-BR, jogo até o menu, 0 armadilhas). **Ainda pendentes:** teste no Zeebo físico, legendas de 3 linhas ou mais (a 3ª linha sai cortada e a 4ª não aparece na janela atual; ver [`relatorio-legendas-ptbr-2026-12-04.md`](ports/zeebo/docs/relatorio-legendas-ptbr-2026-12-04.md)), conferência em jogo dos letreiros/tutoriais/Chao em PT-BR e o desvio relatado nas demos. Estado e plano completos: [`ports/zeebo/docs/zeebo-port-roadmap.md`](ports/zeebo/docs/zeebo-port-roadmap.md).

---

## Especificações do Alvo (Hardware Zeebo)

| Componente | Especificação / Orçamento no Port |
|---|---|
| **SoC / CPU** | Qualcomm `MSM7201A` — **ARM1136EJ-S** @ 528 MHz (`ARMv6` + multiplicador DSP `SMULL`/`SMLAL`/`SMMUL`/`CLZ`), **sem coprocessador VFP/NEON** (`-mfloat-abi=soft`, `0` instruções VFP) |
| **GPU** | **Adreno 130** (ATI Imageon 3D) — **OpenGL ES 1.0 Common-Lite/Common** (`GL_FIXED` 16.16 T&L em hardware, `GL_PALETTE8/4_*_OES`, `GL_IBM_texture_mirrored_repeat`, VBO estático via `eglGetProcAddress`; `AEEIID_GLES11 = NULL` no console físico) |
| **Sistema / SDK** | Qualcomm **BREW 4.0.2**, Zeebo SDK 1.2.4, sincronização de I-cache/D-cache de overlays via `IMemCache1` (`0x0106e415`) |
| **Memória RAM** | Heap de referência de **32 MB** por módulo BREW; módulo de `~23,0 MiB`. Folga e maior bloco livre **a medir no aparelho** (o `zeebx` reporta heap de 64 MiB e não informa total nem maior bloco) |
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
- **Menu de Configuração ao Vivo de 2 Páginas (`zmenu`):** `29` chaves persistidas em `udata/gfx.cfg` (mais `textures=`, o seletor de pacote de texturas) e aplicados instantaneamente sem reiniciar a partida (`L`/`R` alterna entre a Página 1/2 de Gráficos/Áudio/QoL e a Página 2/2 **`EFEITOS DE FASE & CPU`**, com controle granular de `footprints`, `partner_ai` LOD da IA do Tails, `flora_fauna`, `weather`, `crowds`, `mirrors_water`, `shadows` e `fx_glare`, além de `PADRAO DC`, `MODO PS1 + HUD 480P` e `TURBO 240P`).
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
| **Segurar `L + R + Cima` por 3 s** | Sai de qualquer modo/fase de forma limpa direto para o **Seletor de Fases de Debug** |
| **`Start`** durante FMVs ou cutscenes | Pula o vídeo ou a cena de história executando as flags do roteiro (o skip é do port; o jogo original só pula a abertura) |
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
# 1. Copia de seguranca da instalacao e do build (SHA256SUMS; so le a instalacao)
ports/zeebo/tools/backup_install.sh

# 2. Gates + build de release. O check.sh refaz o build ao fim e herda AUDIO do ambiente:
#    sem AUDIO=1 ele termina com o modulo de audio DESLIGADO (o padrao do Makefile e AUDIO=0)
AUDIO=1 CHECK_GAME=1 LC_ALL=C ports/zeebo/check.sh
#    (build de release avulso: env -u DEBUG_TITLE AUDIO=1 LC_ALL=C ports/zeebo/tools/build.sh)
cat build/zeebo/.build_manifest        # audio no modulo = ligado? carimbo unico nos overlays?

# Testes de host e verificacoes avulsas
make -C ports/zeebo host-selftest      # ztexpack, recorte de glifo, ferramentas de pak, gates de hash, fixes do upstream
ports/zeebo/tools/novfp.sh build/zeebo/sa1g.elf
make lint && make test                 # lint e suite do projeto base (make test leva ~14 min)

# Gate de referencia de desenho (exige o carimbo DEBUG_TITLE=0; o check.sh ja faz isto sozinho)
AUDIO=1 LC_ALL=C ports/zeebo/tools/build.sh DEBUG_TITLE=0
ports/zeebo/tools/hash_ref.sh check
env -u DEBUG_TITLE AUDIO=1 LC_ALL=C ports/zeebo/tools/build.sh

# 3. Opcional: extrair vozes em ingles e texturas ocidentais de menu do disco USA Rev A local
python3 ports/zeebo/tools/extract_en_assets.py --jobs 8
#    so as texturas EN, sem tocar no build:  ... --out-dir "$SCRATCH" --jp-dir build/zeebo --only tex

# 4. Comparar o build com as instalacoes do fullset (so leitura) e instalar na pasta de ROMs do zeebx
python3 ports/zeebo/tools/verify_install.py
ports/zeebo/tools/release.sh           # recusa um sa1g.mod com audio desligado

# 5. Gerar o pacote enxuto (~419 MiB JP ou ~467 MiB JP+EN) para a eNAND de 1 GB (containers ZPAK v1 + ZSF2 + FMVs 240p)
python3 ports/zeebo/tools/pack_enand.py \
  "$HOME/zeebo-roms-fullset/Sonic Adventure 1 (Zeebo Port)/mod/199258115" \
  "$HOME/zeebo-roms-fullset/Sonic Adventure 1 (Zeebo eNAND)"

# Atualizacao rapida (< 1 s) do pacote eNAND apos recompilar codigo, .ovl ou .ztx:
python3 ports/zeebo/tools/pack_enand.py \
  "$HOME/zeebo-roms-fullset/Sonic Adventure 1 (Zeebo Port)/mod/199258115" \
  "$HOME/zeebo-roms-fullset/Sonic Adventure 1 (Zeebo eNAND)" --sync-code

# 6. Jogar em janela interativa no zeebx
ports/zeebo/play.sh
```

Instalar, gerar pacotes e sobrescrever arquivos do fullset são passos do dono da máquina: faça o passo 1 antes e confira com `verify_install.py --strict` depois. Os `.ztx` e paks do build são gravados por troca de arquivo, então um rebuild não altera uma instalação feita com hard links. Variáveis dos gates (`CHECK_PTBR`, `GAME_TRAPS_MAX`, `GAME_STACK_MAX_PCT`, `HASH_REF_STRICT`) e as ferramentas de auditoria estão em [`ports/zeebo/README.md`](ports/zeebo/README.md).

---

## Estrutura do Repositório e Documentação

```text
ports/zeebo/          Port nativo do Zeebo (applet BREW, GLES 1.0, áudio IMedia, VFS ZPAK, ZLOC, HID, overlays)
  assets/             Decodificadores PVR (16 bpp direto, Morton Z-order, PALETTE4/8), PVM e PRS
  ninja/              Implementações ARM/C dos kernels de modelo, iluminação, matrizes e auto-testes (selftest)
  platform/           Inicialização EGL/GLES sobre BREW, superfície escalável e mini-libc freestanding
  tools/              Pipeline de build (build.sh, gen_ovl.py, gen_patch.py, pack_enand.py, gen_ptbr.py), gates e auditoria (verify_install.py, audit_ptbr_lines.py, upstream_check.sh)
  tests/              Testes de host (ztexpack, recorte de glifo, ferramentas de pak, gates de hash, fixes do upstream, janela de legendas)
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
- [`ports/zeebo/docs/handoff-2026-12-02.md`](ports/zeebo/docs/handoff-2026-12-02.md) — Snapshot histórico (02/12) da release e do pipeline de localização `ZLOC`; superado pelo roadmap.
- [`ports/zeebo/docs/texturas-ptbr.md`](ports/zeebo/docs/texturas-ptbr.md) — Pacotes de texturas PT-BR/EN, GBIX, exclusões, slots esticados e verificação.
- [`ports/zeebo/docs/relatorio-legendas-ptbr-2026-12-04.md`](ports/zeebo/docs/relatorio-legendas-ptbr-2026-12-04.md) e [`casos-legendas.md`](ports/zeebo/docs/casos-legendas.md) — Corte das legendas longas, plano e casos para reproduzir.
- [`ports/zeebo/docs/upstream-sync.md`](ports/zeebo/docs/upstream-sync.md) — Commits do `reshaped/sonic-adventure` depois da nossa base: o que foi aplicado e o que não se aplica ao Zeebo.
- [`ports/zeebo/docs/checklist-teste-zeebo-fisico.md`](ports/zeebo/docs/checklist-teste-zeebo-fisico.md) — Roteiro para o passe no Zeebo físico.
- [`ports/zeebo/docs/apis-graficas-zeebo-2026-11-25.md`](ports/zeebo/docs/apis-graficas-zeebo-2026-11-25.md) — Limites verificados da Adreno 130 / OpenGL ES 1.0 no Zeebo real.

---

<details>
<summary><strong>Base Upstream — Cobertura da Descompilação Dreamcast (HDR-0001 v1.007)</strong></summary>

Este port é construído sobre a descompilação completa byte-a-byte de *Sonic Adventure* (`HDR-0001`, v1.007) por [reshaped/sonic-adventure](https://github.com/reshaped/sonic-adventure). A base do port é o commit `004279f` do upstream (20/11/2026); dos 3 commits posteriores, os fixes de jogo (`4d0154c`, estouro de `candidates[16]` em `player.c`, e `3f6e72d`, crash ao pular a cutscene do Egg Hornet em `mover.c`) estão aplicados e o resto não se aplica ao Zeebo ([`upstream-sync.md`](ports/zeebo/docs/upstream-sync.md); `ports/zeebo/tools/upstream_check.sh` repete a consulta). Os alvos originais do upstream (`make`, `make check`, `make dc`, `make pc`) permanecem preservados e documentados em [`TOOLCHAIN.md`](TOOLCHAIN.md), [`PORTS.md`](PORTS.md), [`ENGINE.md`](ENGINE.md) e [`TAGS.md`](TAGS.md).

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
