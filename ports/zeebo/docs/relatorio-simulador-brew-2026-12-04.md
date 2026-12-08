# Relatório: o simulador BREW como alvo do port do Sonic Adventure (04/12/2026)

## Resumo

O objetivo era rodar o SA1 (port Zeebo) no BREW Simulator 4.0.2 com o device GEC do SDK do Zeebo, como sugerido por Moon Sarito no Telegram (23/11/2026).
Resultado ao parar: **o jogo ainda não foi visto rodando no simulador**. O que existe:

- o simulador roda sob Wine com o device GEC (skin QTV, tela 640x480, heap de 32 MB);
- um applet de GL ES do SDK desenha um cubo texturizado por um shim de EGL/GLES que escrevi (verificado);
- o `sa1g` (applet + jogo inteiro) compila e liga como DLL i686 de 94 MB; no simulador o `AEEClsCreateInstance` devolve 0 e o timer do jogo começa;
- o último build (correção de relocação) **não foi testado no simulador**. O último teste real, com o build anterior, caiu.

Nada foi commitado. Os arquivos novos e as edições estão no working tree.

## Fontes

- Conversa do Telegram (export em `~/Downloads/Telegram Desktop/ChatExport_2026-11-23/messages.html`, 23/11, 09:08-09:39), reconferida em 04/12: o Moon sugeriu "executar no Simulador usando o GEC Device da SDK do Zeebo" para ver se abre "com os specs do console", mandou rodar o `Simulator.exe` da pasta `bin`, citou um mini tutorial do Guilherme e ressalvou que "nem sempre o que roda no Simulador vai rodar no Zeebo", embora seja o mais próximo de uma confirmação que o pessoal usava na época. O pacote "Zeebo SDK + BREW SDK 4.0.2 + BREW MP SDK" (1074,7 MB) veio de @Hardwarelandia. O export **não** contém o nome "Aristóteles" nem "AppMgr" (uma versão anterior deste relatório atribuía ao Moon a frase sobre o menu do BREW; isso não está no export). A instrução "File > Change Applet Dir" e o `brew_sdk.zip` de 19,5 MB vêm de mensagens de 13/08 que não foram reconferidas aqui.
- O `brew_sdk.zip` (19,5 MB) é genérico (só DevicePack1-4). O GEC está em `ZeeboSDKInstaller.msi` (`GEC_Device.dpk`, já extraído em `~/projects/zeebo-emulator/research/docs/sdk-extract/`).
- O simulador carrega DLLs x86 (`arch=x86;ext=.dll`), não o `.mod` ARM. Por isso o caminho exige um build x86 do applet e do jogo.

## Lab

`~/projects/zeebo-emulator/research/sim-probe/brew-sim-zeebo/` (`run.sh`, `bin/`, `sdk/`, `devicepacks/Zeebo_Device/`, `apps/`).
`run.sh` abre `wine explorer /desktop=brew,1500x1150 Simulator.exe` com o prefixo `~/.wine-brew` (win32). O desktop virtual permite maximizar e ver a skin inteira (1024x933). Xvfb e Xwayland (`DISPLAY=:0`) se comportam igual.
Carga do device: File > Load Device. Applet dir: `~/Desktop/0-brewapps`, symlink para `apps/` (o diálogo é uma árvore, sem campo de texto). `-fsroot` falhou ("Failed to load or initialize the target"; não investigado).

## Achados

1. **GL nativo do simulador quebra sob Wine.** A `OpenGLESExtension.dll` (MSVC debug) lê o ponteiro de interface `0xCCCCCCCC` no primeiro `eglGetDisplay` (RVA 0x9187F), mesmo depois de `EGL_Init`/`GLES_Init` retornarem sucesso. Xvfb×Xwayland não muda nada. Solução: `ports/zeebo-x86/glshim/zglw.c` (EGL + GLES 1.x sobre wgl/opengl32 do Wine, 59 símbolos, GL_FIXED, fixed→float, texturas paletizadas OES, sem VBO). O applet `ogles_demo_02` do SDK renderiza com ele (`tools/build_ogles_demo.sh`). A tela do device continua cinza: o shim abre janela própria.
2. **Áudio:** `IMediaMA5.dll` do simulador não carrega (falta `M5_EmuSmw5.dll`). O áudio provavelmente não toca no simulador.
3. **O .mif de 60 bytes do zeebx não serve ao simulador.** Usei o `helloworld.mif` com o ClassID 0x0BE07003 em 0x2b5a e o nome UTF-16 em 0x2b14.
4. **DLL i686 sem CRT do mingw.** Com a CRT, `LoadLibrary` falha em silêncio (só aparece "Unknown Error (1)" no device). Entrada própria: `-nostartfiles -Wl,-e,_zEntry@12`. Também precisa de `-static-libgcc` (senão falta `libgcc_s_dw2-1.dll`).
5. **PE × ELF:**
   - `ld -r` com script não funciona em PE; as marcas `<P>_data_start/_end` dos programas viram `objcopy --add-symbol`.
   - `objcopy --weaken` em COFF cria weak externals com alias absoluto: referências sem relocação de base ou indefinidas. Esta foi a causa do último crash (salto para o endereço da base preferida 0x6bf80000 com a DLL carregada em 0x71720000).
   - `--defsym` também vira absoluto; os apelidos de dados passaram a `alias_x86.py`.
   - `__asm__("nome")` do `asm.c` não leva o `_` do i686.
   - `--redefine-sym A=B` (valor separado) exige tratamento no wrapper do objcopy.
6. **Cabeçalhos:** o GCC do mingw (Debian) injeta `#include_next` nos cabeçalhos do compilador; com `-nostdinc` isso quebra. `toolchain/mkinc.sh` copia os cabeçalhos sem essas linhas.

## O que foi construído (em `ports/zeebo-x86/`)

- `toolchain/xwrap.py` + symlinks `arm-none-eabi-*`: o `game.mk` e o `Makefile` do port rodam inteiros, com `OUT`/`BUILD` em `build/zeebo-x86/`. Flags x86: `-funsigned-char -malign-double -msse2 -mfpmath=sse`, sem `-ffunction-sections`.
- `tools/build_x86.sh` → `tools/link_x86.sh`: compila o jogo (4096 objetos, 251 programas) e o applet (61 objetos), gera as duplicatas (`gen_dups_x86.py`, trampolim `jmp *zfn_F`), armadilhas (`gen_traps_x86.py`) e liga `build/zeebo-x86/sa1g.dll`.
- Sem overlays: os 251 programas ficam linkados na DLL.
- `glshim/zglw.c`, `ztrace.c` (rastro em `C:\sa1g_trace.log`, ou seja `~/.wine-brew/drive_c/`, com handler de exceções que loga registradores e pilha), `print.mk`, `tools/sa1g.def`.
- Edições em `ports/zeebo/` (guardadas por `__ZX86__`, sem efeito no ARM): `zthreads.c` (troca de contexto i686), `zgdfs.c` (`zovl_ok = 1`), `zgame.c` (`ZPROG_MAX` 320), `zrebase.c` (`ZSYM()`). Em `zshim.c` a assinatura de `_builtin_fsca` mudou de `int32_t` para `long` (também vale para o ARM; compila nos dois).

## Estado ao parar

- Último build: `build/zeebo-x86/sa1g.dll` (17:08, base 0x20000000), copiado para `apps/sa1g/` às 17:09:29. Só 6 símbolos viram armadilha: `light_ry`, `light_rz`, `nj_screen_`, `nj_scr_aspect_y_`, `zshim_trap` e `_pei386_runtime_relocator`.
- Verificação estática: não restam ponteiros de dados sem relocação (só falsos positivos de texto ASCII).
- O diálogo de crash que o usuário colou por último era de uma execução com a DLL antiga (módulo em 0x71720000, tamanho 0x56c3000; o rastro não foi tocado desde 16:59). O build novo não tem teste conhecido.
- Testes do projeto (`make test`, `check.sh`, `hash_ref.sh`) não foram rodados nesta frente.

## O que falta (ordem)

1. Rodar o build novo e ler `tail ~/.wine-brew/drive_c/sa1g_trace.log`. Se carregou, a primeira linha é `zEntry reason=1`.
2. Se o jogo chegar a desenhar, conferir a janela do shim (título "Sonic Adventure (BREW Simulator + GL shim)").
3. Dados: os symlinks de `build/zeebo/` em `apps/sa1g/` (2755 entradas, inclui lixo como `*.o`/`*.c`); confirmar que o `IFILEMGR` do simulador abre por nome relativo ao diretório do applet.
4. Áudio (`IMediaMA5`), entrada (IHID/teclas AVK_* do device GEC), hash de estado (`zs_hash`) contra `tools/estado_hash.ref` (pode divergir por `GETUPTIMEMS`/`ISHELL_SetTimer`).
5. Substituir o `--allow-multiple-definition` por uma resolução explícita, se der.
6. Decidir se o simulador compensa em relação ao zeebx-emu para validar o jogo.

## Riscos e incertezas

- Heap: o device tem 32 MB e, no console, o `.mod` inteiro e o bss ficam dentro dele (pico estimado ≈ 36 MB em `handoff-2026-11-22.md`, ainda acima dos 32 MB). No simulador a DLL e o `zdc_ram` ficam fora do heap, então só os `malloc` (≈ 5 MB) contam: **o simulador não vai revelar um estouro de heap do console**, e não serve como medida de RAM.
- Layout de structs x86 × ARM (alinhamento de `double`/`long long`) foi igualado com `-malign-double`, mas não verificado em estruturas de save.
- O guia do Zeebo diz ARM11 big-endian; o port atual usa little-endian. Não conferido.
- Os 142 símbolos `.weak.*` que restam na DLL são referências indefinidas (valor 0) ou aliases do próprio GCC; não foi verificado um a um.

## Não feito / não testado

- Mudar a versão do Windows do prefixo Wine para winxp (comando bloqueado sem aprovação, nunca executado); não é causa conhecida de nada.
- `-fsroot`/`-config`/`-noread` do `Simulator.exe` (só `-fsroot` foi tentado, e falhou).
- Compilação ARM dos arquivos editados em `ports/zeebo/` (`zthreads.c`, `zgdfs.c`, `zgame.c`, `zrebase.c`, `zshim.c`) não foi refeita depois das edições; as mudanças são guardadas por `__ZX86__`, exceto a de `zshim.c` (`long` no lugar de `int32_t`, que no GCC ARM já é `long`, igual ao `intrinsics.h`). Rodar `make test`/`check.sh` antes de commitar.

## Documentos e branch

Branch atual: `zeebo-port`. Aqui estão (não commitados) este relatório, `ports/zeebo/docs/plano-simulador-x86.md` (plano F1-F5 e auditoria; a seção "Execução (04/12, tarde)" cobre só até o shim de GL) e `ports/zeebo-x86/README.md`. O `simulador-x86.md` existe só na branch `zeebo-x86-sim`.
