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

    # Instalar na biblioteca do zeebx (.mod + todos os 249 .ovl correspondentes)
    ports/zeebo/tools/release.sh

## Layout

- `app.c`, `z*.c`: applet BREW, sink GLES 1.0 (`zstrip.c`, `zlive.c`,
  `ztexture.c`), áudio (`zaudio.c`, `zmix.c`), GDFS/overlays (`zgdfs.c`),
  Shinobi/VMU (`zshinobi.c`), entrada (`zhid.c`, `zboom.c`), arena (`zrebase.*`).
- `ninja/`, `assets/`, `platform/`: shims Ninja, decoders PRS/PVM/PVR, EGL/libc.
- `tools/`: `build.sh`, `gen_ovl.py`, `gen_dups.py`, `gen_patch.py`,
  `gen_rebase.py`, `gen_traps.py`, `vmu_build.py`, `pvmdump.py` e gates.
- `game.mk`: compilação e linkagem do jogo completo e overlays `.ovl`.

Nenhum asset, ROM ou `1ST_READ.BIN` faz parte deste repositório.
