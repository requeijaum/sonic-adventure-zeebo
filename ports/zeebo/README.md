# Port Zeebo (BREW / ARM1136EJ-S sem VFP / OpenGL ES 1.0-CM)

Port do Sonic Adventure para o Zeebo a partir deste decomp. Estado, marcos e
histórico em [docs/roadmap-ate-o-titulo.md](docs/roadmap-ate-o-titulo.md);
notas de hardware/GL em [docs/apis-graficas-zeebo-2026-11-25.md](docs/apis-graficas-zeebo-2026-11-25.md).

O jogo completo (`sa1g.mod` + 249 overlays `.ovl`) compila em ARM32 soft-float
(`752 de 752 objetos`, `duplicatas: 0`, `0` instruções VFP): fases, chefes,
adventure fields, minigames, vídeos Sofdec (`pl_mpeg`), música/vozes MP3+ADPCM
via `IMedia`, SFX pré-renderizados (`.zsf`), VMU de 8 cartões e controles Z-Pad
/ Boomerang via `IHID`. `sa1z.mod` permanece como applet isolado de auto-teste.

## Pré-requisitos (fora do repositório)

- `arm-none-eabi-gcc`, `python3`, `make`, `wine` (para `elf2mod.exe`) e `zeebx`.
- SDK Zeebo/BREW (`VENDOR=`, padrão `../zeebo_demoscene/vendor`).
- SH4ZAM em `tools/sh4zam` (ou `SHZAM=` em `ports/zeebo/local.mk`).
- Árvore gerada do decomp (`build/gen/`, via `make pc`) e disco preparado em
  `build/zeebo` (`tools/stage_disc.sh`, `tools/adx2media.py`, `tools/sfx_render`).

## Emulador e `tools/env.sh`

Os scripts de build/gates leem `ports/zeebo/tools/env.sh` (local, ignorado pelo
git) ou `ports/zeebo/tools/env.sh.example`:

- `ZEEBX_COPYTEX`: binário CLI do checkout `zeebx-emu-copytex`, usado pelos
  gates determinísticos (`tools/hash_ref.sh`, `tools/hash_gate.sh`,
  `tools/dd_matrix.sh`). Trocar o binário muda os hashes de quadro.
- `ZEEBX_V060`: usado por `check.sh`, `play.sh`, `tools/frame_hash.sh` e
  `tools/instr.sh` (por padrão aponta para `ZEEBX_COPYTEX`; aceita `ZEEBX=...`).
- `ZEEBX_APPIMAGE`: AppImage Qt para uso interativo (sem CLI headless).

## Build, gates e publicação

    # Build de release (fluxo normal de título + som ligado)
    env -u DEBUG_TITLE AUDIO=1 LC_ALL=C ports/zeebo/tools/build.sh

    # Build para o gate de referência (pula abertura/filme direto ao menu debug)
    AUDIO=1 LC_ALL=C ports/zeebo/tools/build.sh DEBUG_TITLE=0
    ports/zeebo/tools/hash_ref.sh check
    ports/zeebo/tools/novfp.sh build/zeebo/sa1g.elf
    make -C ports/zeebo host-selftest

    # Verificação rápida do applet + jogo completo
    ports/zeebo/check.sh
    CHECK_GAME=1 ports/zeebo/check.sh

    # Opcional: extrair vozes EN (event_adx_en.zva + sa1_sfx_en.pak) e texturas de menu EN (sa1_tex_en.pak) do disco USA Rev A
    python3 ports/zeebo/tools/extract_en_assets.py --jobs 8
    # So as texturas EN, num diretorio de rascunho (nao toca no build): --only tex|sfx|voice, --jp-dir = de onde ler os .prs/.pvr JP
    python3 ports/zeebo/tools/extract_en_assets.py --out-dir "$SCRATCH" --jp-dir build/zeebo --only tex

    # Instalar na biblioteca do zeebx (.mod + todos os 249 .ovl correspondentes)
    ports/zeebo/tools/release.sh

    # Gerar ou sincronizar a distribuicao enxuta para eNAND de 1 GB (~419 MiB base JP / ~467 MiB JP+EN)
    python3 ports/zeebo/tools/pack_enand.py \
      "$HOME/zeebo-roms-fullset/Sonic Adventure 1 (Zeebo Port)/mod/199258115" \
      "$HOME/zeebo-roms-fullset/Sonic Adventure 1 (Zeebo eNAND)"
    # Apos recompilar apenas codigo/.ovl/ptbr.ztx (<1 s):
    python3 ports/zeebo/tools/pack_enand.py \
      "$HOME/zeebo-roms-fullset/Sonic Adventure 1 (Zeebo Port)/mod/199258115" \
      "$HOME/zeebo-roms-fullset/Sonic Adventure 1 (Zeebo eNAND)" --sync-code

### Fluxo seguro de release (ordem recomendada)

    ports/zeebo/tools/backup_install.sh                 # 1. copia da instalacao e do build, com SHA256SUMS
    AUDIO=1 CHECK_GAME=1 ports/zeebo/check.sh           # 2. gates; o check.sh refaz o build ao fim e herda AUDIO do ambiente
    cat build/zeebo/.build_manifest                     # 3. audio no modulo = ligado? carimbos sem MISTURADOS?
    python3 ports/zeebo/tools/verify_install.py         # 4. instalacao x build, so leitura (--strict reprova)

Sem `AUDIO=1` no ambiente o `check.sh` termina com um módulo de áudio **desligado** (`AUDIO=0` é o padrão do
`Makefile`): foi o que o manifesto mostrou em 04/12 depois de um `CHECK_GAME=1` sem a variável. Confira sempre o
passo 3 antes de `release.sh`.

`release.sh` recusa um `sa1g.mod` sem áudio (`RELEASE_FORCE=1` ignora). Os `.ztx` e paks do build são gravados por
troca de arquivo (`.tmp` + `os.replace`), então um rebuild não altera uma instalação feita com hard links.

### Variáveis e ferramentas dos gates

- `CHECK_GAME=1 check.sh` falha em símbolos indefinidos, em armadilhas acima de `GAME_TRAPS_MAX` (padrão `0`), se a pilha da
  corrotina do jogo passar de `GAME_STACK_MAX_PCT` (padrão `75`) de 128 KiB e se as
  legendas PT-BR piorarem contra `tools/ptbr_lines_baseline.json`. Exige o gate PT-BR (`sa1_tex_ptbr.pak` +
  `tools/estado_hash_ptbr.ref`); `CHECK_PTBR=0` o pula de forma explícita. Exporta `HASH_REF_STRICT=1`.
- `hash_ref.sh`: `PTBR=1` mantém o pak PT-BR (recusa com saída 5 se ele não existir); `HASH_REF_BUILD=DIR` troca a
  pasta do build (usado pelos testes de falha induzida); um `.hash_hold` órfão é devolvido ao iniciar.
- `tools/audit_ptbr_lines.py [--where] [--baseline F]`: estima legendas com 3+ linhas ou linha > 512 px num `.ztx`
  (métrica de fonte, não contagem em jogo); `--where` aponta banco/pessoa/ramo/item para reproduzir a fala.
- `tools/ram_summary.py LOG`: resume `sa1z: ram livre=`, `mem ...` e o pico da pilha do jogo (`--max-stack-pct`) de um log.
- `tools/upstream_check.sh [--add] [--fetch]`: commits do upstream depois da base (`tools/upstream.base`), por área; ver
  `docs/upstream-sync.md`. `tools/doc_state_check.py`: avisa quando o "Build atual" dos docs difere de `.build_manifest`.
- `tools/verify_install.py` (só leitura) e `tools/backup_install.sh`: instalação x build e cópia de segurança.
- `tools/zpak_strip.py PAK NOME...`: remove containers de um ZPAK sem os discos de origem.
- `tools/verify_tex_ptbr_pak.py [--sheets DIR]`: estrutura, decodificação, GBIX contra o JP e exclusões dos paks.
- Testes de host: `make -C ports/zeebo host-selftest` roda `test_ztexpack`, `test_bitmap_clip`, `test_zpak_tools.py`,
  `hash_ref_gates_test.sh`, `upstream_fixes_test.sh` e `legend_window_test.py`.

## Configuração em runtime (`udata/` e Menu ao Vivo `L+R+Baixo`)

Segurar **`L + R + Baixo` por 3 segundos** no gamepad (ou apertar **`*`** no teclado) abre o
**Menu de Configuração ao Vivo** sobre o jogo: quase todos os parâmetros mudam na hora sem
resetar a partida (`B`/`Start` grava em `udata/` e fecha; `X` cancela; `L + R + Esquerda` por
1 s ou `#` alterna o Profiler HUD; `L + R + Cima` por 3 s abre o seletor de fases de debug).

Configuração em `mod/<id>/udata/gfx.cfg` (quando ausente ou sem nenhuma chave válida antes da primeira execução, o jogo gera automaticamente um `udata/gfx.cfg` no boot com o perfil **`PADRAO DC`**):

- `udata/gfx.cfg` (arquivo unificado com todas as 30 chaves, distribuídas em 2 páginas `L`/`R` no `zmenu`):
  - `res3d=100|75|62|50|37|25|auto` + `upscale=linear|nearest`: `100` (padrão DC) mantém o 3D
    nativo em `640×480` sem passe de cópia; `25..80` ou `auto` renderizam o 3D em
    sub-resolução / auto-escala dinâmica por FPS via `glCopyTexSubImage2D`, mantendo
    HUD, legendas e menus em `640×480` nativo (quando `dynres=100`);
  - `dynres=100|75|50`: escala da superfície EGL inteira (`100` padrão DC `640×480`; `50` =
    `320×240` via `EGL_QUALCOMM_surface_scale`, usado também nos perfis `PS1 + HUD 480P` e `TURBO 240P`);
  - `drawdist=10..100`: percentual inteiro da distância de desenho (`100` = padrão DC cheio);
  - `bpp=32|16|8|4`: profundidade das texturas (`32` padrão DC; `16` = 565/5551/4444;
    `8`/`4` = `GL_PALETTE8/4_*_OES` CLUT estilo PS1 via `glCompressedTexImage2D`;
    entra em vigor na próxima carga de texturas de fase/evento);
  - `filter=linear|nearest`: `nearest` usa `GL_NEAREST` (atualizando também as texturas
    já carregadas na VRAM) e pula o `alpha_bleed` na CPU;
  - `fastalpha=0|1`: promove alfa modulado texturizado comum para `GL_ALPHA_TEST` 1-bit;
  - `dither=1|0`: `0` chama `glDisable(GL_DITHER)`;
  - `wobble=0|1|2`: estética PS1 de *vertex wobble* estilo GTE (`0` desligado; `1` suave `320×240`;
    `2` forte `160×120` — arredondamento simétrico sem viés em espaço de vista re-ancorado em
    `model->center` apenas nos modelos locais, preservando `WORLD_LAND` e a perspectiva 100% intactos);
  - `weld=1|0`: `0` desliga a costura de vértices dos membros (`player_update_welds`),
    mantendo os `WELD_MARK` de gameplay e zerando reconversões do Sonic no `mcache`;
  - `anim=0|1|2`: `0` = interpolação `Q16` + splines (padrão DC), `1` = linear `Q16` sem splines
    Catmull-Rom, `2` = keyframes secos (`t=0`) estilo PS1;
  - `lantern=0|1`: `1` ativa a iluminação original do Dreamcast (*Lantern Engine*, lendo as
    paletas `PL_*.bin` de `sa1_live_palette` + offsets especulares em aritmética 100% inteira);
  - `wide=0|1`: `1` ativa Widescreen `16:9` anamórfico nativo (`port_view_aspect = 0,75`,
    mantendo `4:3` nas demos attract para preservar `rand()` determinístico);
  - `fps=30|60`: `30` (padrão DC) trava em 2 VSyncs (`33,33 ms`); `60` libera 60 FPS reais nos
    menus e ativa o split-frame dinâmico de 60 FPS nas fases/campos (`port_toggles[TOGGLE_FAST]`
    sincronizado em `sa1_live_screen` + `eglSwapIntervalOES = 1`);
  - `dlc=0..8`: seletor de DLCs sazonais de 1999 sobre qualquer cartão VMU (`0` = usar o do
    cartão VMU, `1` = Natal `509`, `2` = Halloween `505`, `3` = Samba GP `511`, `4` = Y2K `510`,
    `5` = US Launch `501`, `6..8` = Missões `504/506/508`, lendo `udata/dlc_<code>.vms` ou `dlc/dlc_<code>.vms`);
  - `supersonic=0|1|2`: Modo Super Sonic nas fases comuns (`1` padrão QoL = aperta Ação `B`/`X`
    no ar com `50+` anéis, tocando `SPRSONIC` e consumindo `1` anel/s; `2` = sempre ativo; `0` = desligado);
  - `lang=pt|en|es|jp`: idioma dos diálogos, cutscenes, dicas da Tikal, chefes e avisos de
    sistema (`pt` padrão QoL = Português Brasileiro via `ptbr.ztx`; `en` = Inglês via `en.ztx`;
    `es` = Espanhol via `es.ztx` com `¡`/`¿` invertidos e `ñ`/`ü`; `jp` = Japonês original,
    trocando o arquivo `.ztx` em RAM na hora sem resetar a partida);
  - `voice=jp|en`: idioma das vozes (`event_adx.zva` / `event_adx_en.zva` + bancos de gameplay
    `sa1_sfx_en.pak`, gerados localmente por `tools/extract_en_assets.py`). Controla só o áudio
    (e o pacote de texturas quando `textures=auto` e `lang=jp`);
  - `textures=auto|jp|en|pt`: pacote de texturas (linha `PACOTE TEXTURAS` do `zmenu`). `auto` segue o idioma
    das legendas (PT-BR → `sa1_tex_ptbr.pak`; EN/ES → `sa1_tex_en.pak`; JP → originais). Os paks PT e EN são
    mutuamente exclusivos em runtime; ver `docs/texturas-ptbr.md`;
  - `vmu=0|1|2|3`: Picture-in-Picture da tela LCD `48×32` da VMU do Dreamcast no canto
    inferior direito (`0` = desligado por padrão, `1` = LCD clássico 2×, `2` = backlit verde 2×,
    `3` = LCD grande 3×);
  - `freecam=1|2|0`: câmera livre analógica 360° no analógico direito `RX/RY` com proteção de
    colisão de paredes (`1` = normal por padrão, `2` = eixos invertidos, `0` = desligada);
  - Página 2/2 (`EFEITOS DE FASE & CPU`, `0` = `PADRAO DC`, `1` = `LEVE`, `2` = `OFF`, sempre
    forçados em `0` durante `demo_playing` ou `event_in_control()`):
    `footprints=0|1|2`, `partner_ai=0|1|2` (LOD da IA do Tails em `npc.c`),
    `flora_fauna=0|1|2`, `weather=0|1|2`, `crowds=0|1|2`, `mirrors_water=0|1|2`,
    `shadows=0|1|2`, `fx_glare=0|1|2` e `debug_spawn=1|0` (`SPAWN LIVRE (DEBUG)`: quando `1`,
    escolher um personagem fora da campanha daquela fase pelo `STAGE SELECT` `L+R+Cima` herda o
    ponto inicial real da fase em vez de cair na origem `0, 0, 0` do Dreamcast; nunca afeta
    modo história, Trial ou demos);
  - `prof=0|1|2|1L`: modo do Profiler HUD (`0` desligado por padrão; `1L` grava também `udata/tprof.log`).
- Co-op 2 Jogadores com Tails: conectar um 2º controle USB/HID (`Z-Pad`/`Boomerang`/USB) ativa automaticamente a porta `B0` do Shinobi em tempo real (sem reset) para o Jogador 2 controlar o Tails nas fases do Sonic.
- Overrides legados separados (`udata/dynres.cfg`, `udata/drawdist.cfg`, `udata/prof.cfg`) continuam aceitos para scripts de teste, mas salvar pelo menu consolida tudo em `udata/gfx.cfg`.

## Layout

- `app.c`, `z*.c`: applet BREW, sink GLES 1.0 (`zstrip.c`, `zlive.c`,
  `ztexture.c`, com VBO estático `GL_ARB_vertex_buffer_object` e decode PVR 16 bpp
  direto por aritmética tesseral Morton), áudio (`zaudio.c`, `zmix.c`, `ZSF2`),
  containers VFS `ZPAK` v1 (`zfile.c`), localização PT-BR (`zloc.c`), GDFS/overlays
  (`zgdfs.c`), Shinobi/VMU (`zshinobi.c`), entrada (`zhid.c`, `zboom.c`), arena (`zrebase.*`).
- `ninja/`, `assets/`, `platform/`: shims Ninja, decoders PRS/PVM/PVR, EGL/libc.
- `tools/`: `build.sh`, `gen_ovl.py`, `gen_dups.py`, `gen_patch.py`, `gen_ptbr.py`,
  `pack_enand.py`, `gen_rebase.py`, `gen_traps.py`, `vmu_build.py`, `pvmdump.py` e gates.
- `game.mk`: compilação e linkagem do jogo completo e overlays `.ovl`.

Nenhum asset, ROM ou `1ST_READ.BIN` faz parte deste repositório.
