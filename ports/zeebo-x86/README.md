# ports/zeebo-x86 — o sa1g (applet + jogo) como DLL i686 para o BREW Simulator

Alvo: `build/zeebo-x86/sa1g.dll`, carregada pelo BREW Simulator 4.0.2 (device GEC) sob Wine. Plano/auditoria: `ports/zeebo/docs/plano-simulador-x86.md`.

## Como construir
    ports/zeebo-x86/tools/build_x86.sh      # game.mk + Makefile do port com o toolchain falso, depois link_x86.sh
Instalar no simulador (lab em ~/projects/zeebo-emulator/research/sim-probe/brew-sim-zeebo): copiar a DLL para `apps/sa1g/`,
symlinks dos dados de `build/zeebo/` em `apps/sa1g/`, e `apps/sa1g.mif` (copia do helloworld.mif com ClassID 0x0BE07003 em 0x2b5a e
o nome UTF-16 em 0x2b14: o .mif de 60 bytes do zeebx nao serve ao simulador).

## Como funciona
- `toolchain/xwrap.py` (symlinks `arm-none-eabi-*`): traduz gcc/ld/nm/objcopy para `i686-w64-mingw32-*`, tira/poe o `_` dos simbolos,
  ajusta flags (`-funsigned-char -malign-double -msse2`, sem `-ffunction-sections`), entende `objcopy --opcao VALOR`.
  `mkinc.sh` copia os cabecalhos do GCC do mingw sem `#include_next` (sem a CRT do mingw).
- `ld -r` com script nao funciona em PE: as marcas `<P>_data_start/_end` dos programas saem de `objcopy --add-symbol` (xwrap.py).
- Sem overlays: os 251 programas ficam linkados (`gen_dups_x86.py`, trampolim `jmp *zfn_F`); `zgdfs.c` marca `zovl_ok` e `zgame.c`
  guarda copia do `.data` de cada programa (`__ZX86__`).
- PE: `objcopy --weaken` vira weak external com alias absoluto (sem reloc de base, ou indefinido). Por isso nao ha `integrate.py`:
  o applet vem primeiro no link e `--allow-multiple-definition` faz o applet vencer; apelidos de dados (`draw_palettes`...) via `alias_x86.py`.
- `glshim/zglw.c`: EGL + GLES 1.x sobre wgl (a OpenGLESExtension.dll do simulador cai em eglGetDisplay sob Wine).
- `ztrace.c`: ponto de entrada sem CRT (`-nostartfiles -e _zEntry@12`; a CRT do mingw faz o LoadLibrary falhar no simulador),
  rastro em `C:\sa1g_trace.log` (Wine: `~/.wine-brew/drive_c/`) com handler de excecoes que loga registradores.
- `zthreads.c` ganhou troca de contexto i686 (`__ZX86__`). Base da imagem 0x20000000 (fora do que o simulador mapeia).

## Estado (04/12, noite)
Carrega no simulador, `AEEClsCreateInstance` devolve 0 e o timer do jogo comeca. O ultimo teste (antes das correcoes de reloc/alias
acima) caiu ao saltar para o endereco da base preferida: referencias a simbolos fracos sem relocacao. As correcoes foram feitas mas
ainda nao rodadas no simulador. Falta: verificar a janela do shim, fs: do disco, audio (IMediaMA5 nao carrega), hash de estado.
