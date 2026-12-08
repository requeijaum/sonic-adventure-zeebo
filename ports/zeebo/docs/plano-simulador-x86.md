# Plano: SA1 no BREW Simulator (x86) com o device GEC — investigação de 2026-12-04

Rascunho, sem código. Pasta pronta do simulador: `~/projects/zeebo-emulator/research/sim-probe/brew-sim-zeebo/`
(`run.sh`, `devicepacks/Zeebo_Device/` = GEC extraído do `ZeeboSDKInstaller.msi`, `apps/` = applet dir).
Escopo anterior (branch `zeebo-x86-sim`): `docs/simulador-x86.md`.

## O que foi verificado

- O simulador abre no Wine com o GEC (título "GEC_Device", heap 16 MB, tela 640x480) e roda uma DLL i686
  (`helloworld.dll` do vendor/brew40 mostrou "Hello World"). Janela: precisa de desktop virtual do Wine + maximizar (skin 1024x933).
- O simulador só executa DLL x86 (strings: `arch=x86;ext=.dll`; `_QEmulator2_Create` é export do exe, não emulador ARM).
- Teste de sintaxe (nenhum arquivo gerado no repo): os mesmos comandos do `game.mk` (492 compilações do jogo), com
  `i686-w64-mingw32-gcc -fsyntax-only` no lugar do `arm-none-eabi-gcc`: 317 de 325 fontes únicas passam.
  As 8 falhas: `strupr` conflitante (mingw `string.h` entrou porque tirei `-nostdinc` no teste; com `-nostdinc` some) e
  `present.c` com `-marm` (flag ARM que o game.mk passa a esse arquivo). Ou seja: o C do jogo já é ILP32 portátil;
  não há SH-4/ARM nele fora dos trechos abaixo.
- Código ARM do port (o que precisa de substituto em x86): `zthreads.c` (2 blocos `__asm__`: troca de contexto),
  `zarm11_asm.h` (4: matemática rápida; há caminho C?), `zrebase.c` (1: rótulo `field_messages`), `softfloat.c`/`string.c`/`fmaf`/`libm.o`
  (libc/FP do alvo sem VFP).
- Já portátil: `ZDC()`/`zdc_ram` (arena em .bss, 4,45 MB, `unsigned long` = 32 bits em i686), decodificador ADX, `pvr.c`/`pvm.c`/`prs.c`, `zboom`, gerador de strips.
- Código BREW do port (não muda, o simulador o oferece): `app.c` (AEEApplet, timer, `GETUPTIMEMS`), `platform/brew_egl.c` (IDIB → EGL),
  `zhid.c` (IHID; o SDK traz `IHID.dll` e `AEEHID*.h` em `sdk/ihid/`), `zaudio.c` (IMedia), `zfile.c` (IFILEMGR, `fs:/~/` → `fs:/mod/<modid>`).
- Overlays: 249 `.ovl` carregados por `zinst`/`zgdfs` (código ARM em região). [CORRIGIDO na auditoria] "duplicatas 0" NÃO significa que não há
  nomes repetidos entre programas: o `game.mk` os resolve com `tools/gen_dups.py` (renomeia para `P__S` e gera `zdups.c`, cópia ao abrir o programa),
  `--weaken` e `INTEGRATE_DROP`. Em x86 é preciso reaproveitar esse mecanismo (com `i686-w64-mingw32-objcopy/nm`) ou linkar programas separados
  como o `make pc` do upstream; linkar tudo num bloco só não basta.
- Já existe um gate lógico que dá para reaproveitar: `tools/hash_ref.sh` + `tools/estado_hash.ref` (hash rolante do que o jogo
  envia ao GL, a cada 64 quadros, entrada fixa). Se o x86 reproduzir o mesmo hash, é a primeira comparação ARM×x86 do port.
  Condições: SSE2 (`-mfpmath=sse`, sem x87), `-ffp-contract=off` (o game.mk já usa), mesma `libm.c`/`fmaf` do port (não a do mingw).
- Referência extra que já existe: `make pc` (upstream, `engine/native`, x86-64 + Vulkan) roda o mesmo C do jogo no PC.
  Serve de segunda referência de lógica sem o nosso shim; não substitui o simulador (não passa pelas APIs BREW/GL ES do Zeebo).

## Fases (cada uma com saída verificável)

F1 — Cadeia com o applet de auto-teste (`sa1z`): `app.c` + `brew_egl.c` + `AEEModGen/AEEAppGen` como DLL i686; `.mif` do `sa1z` no applet dir.
   Pronto quando: o simulador abre o applet, o EGL/GLES cria contexto (OpenGLESExtension.dll) e o cubo/painel de teste aparece.
   Incógnitas: DLL de mingw (cdecl, `-static-libgcc`, entrada sem CRT) aceita pelo loader; o `.bid`/class id; se o IDIB→EGL funciona no Wine.
F2 — Jogo completo estático: lista de fontes do `game.mk` com mingw i686 (`-nostdinc -ffreestanding`, `-msse2 -mfpmath=sse`), `zlibc.c` no lugar da CRT;
   trocar os 4 pontos ARM (threads → fibras ou asm x86; `zarm11_asm.h` → C; rótulo `field_messages` em `.globl` de x86; softfloat fora).
   Pronto quando: DLL linka sem símbolos indefinidos (hoje o link ARM fecha com os shims do port) e abre no menu debug do jogo.
F3 — Dados: `fs:` do simulador apontando para a pasta do build (disco preparado em `build/zeebo`, ~419 MB), via applet dir / `-fsroot` (aceito, mas pede a árvore `mif/ mod/`).
F4 — Gate de estado: rodar o mesmo `KEYS`/100 s e comparar o hash com `estado_hash.ref`. Divergência = candidata a bug específico de ARM
   (alinhamento, cache de instruções, relocação RO×RW, soft-float) ou diferença de libm.
   Verificado em 2026-12-04 para o F4 (executável de teste fora do simulador):
   - `gcc -m32` hospedado NÃO funciona neste host: falta `gcc-multilib`/`libc6-dev-i386` (`bits/libc-header-start.h` ausente); só o runtime
     `libc6-i386` está instalado. clang 19 existe, mesmo problema de headers/libgcc 32-bit.
     Caminho sem instalar nada: `i686-w64-mingw32-gcc` gerando um `.exe` console que roda no Wine (o mesmo compilador da DLL do F2).
     Alternativas: instalar `gcc-multilib` (pede sudo; não fiz), ou clang `-m32 -ffreestanding -nostdlib` com syscalls próprias (o port já é freestanding).
   - O "estado hash" NÃO vem do zeebx: é `zs_hash` do próprio `zstrip.c` (FNV de contagem, 1º vértice, matriz e `st_tex+st_blend` de cada strip),
     impresso por `app.c` a cada 64 quadros APRESENTADOS (`zlog("estado","hash")`). Logo o x86 usa o mesmo código, sem depender de código GPL.
     O stub de GL só precisa devolver nomes de textura iguais aos do zeebx (o hash mistura `st_tex`): confirmar como o port os aloca.
   - Ressalva importante: quantos passos de jogo rodam por quadro apresentado depende do relógio (`GETUPTIMEMS`: `t_pres_end >= 17`,
     `ISHELL_SetTimer`, `Z_MENU30`). No zeebx o relógio vem do custo do ARM emulado; no x86 com relógio virtual o escalonamento pode ser outro,
     então o hash "a cada 64 quadros apresentados" talvez NÃO coincida mesmo com lógica idêntica. Solução prevista: um segundo log ancorado no contador
     de quadros do próprio jogo (independe de tempo), nas duas builds, e regerar a referência ARM no zeebx. Isso exige uma mudança pequena em `app.c`
     (código; só depois de aprovado).
F5 — Opcionais: IHID com teclado/gamepad do simulador; áudio IMedia; checagem de alinhamento do simulador ligada.

## Riscos e dúvidas em aberto

1. O guia do Zeebo (0.97 §4.3) diz que o ARM11 do Zeebo é big-endian. O port roda little-endian no zeebx e no aparelho; conferir
   com o `zeebo-platform.md` antes de confiar em qualquer comparação binária. (Não afeta o hash lógico no x86.)
2. Heap: o `GEC_Device.dpk` configura 16 MB; o guia fala em 32 MB do console. Ajustar no `.dpk` para a comparação de uso de RAM ser justa.
3. Valor real: o simulador valida lógica + contratos AEE; não valida cache/relocação/threads ARM. O ganho principal é o F4 (referência x86 do hash).
   Se o F4 for o objetivo, o mesmo objeto x86 poderia rodar num executável Linux `-m32` com um AEE simulado, sem Wine e sem simulador,
   mais rápido de iterar. O simulador entra para validar o contrato BREW/IHID/GL do `app.c`.
4. Desempenho do Wine/GL em Xvfb (llvmpipe): só importa para F1/F5; o F4 não depende de renderizar.

## Próximo passo sugerido

F1 em branch própria (partindo da `zeebo-port` atual, com a árvore suja intacta). Estimativa: F1 ~meio dia; F2 ~2–3 dias (o grosso é a troca de contexto e o link);
F3/F4 ~1 dia depois que F2 abrir o menu.

## Auditoria do plano (2026-12-04) — verificado contra as fontes

Confirmado por teste:
- Cobertura de compilação i686 (mingw, mesmas flags do port, sem `-march`/`-mcpu`): dos 61 fontes que o `Makefile` do port compila (`app.c`, `zstrip.c`,
  `zhid.c`, `brew_egl.c`, `AEEModGen.c`, SDK GL etc.), **60 viram objeto i686 sem mudar uma linha**; só `zthreads.c` falha (asm ARM: `.arm`, `{r4-r11}`).
  Esses 60 deixam 16 símbolos indefinidos, todos esperados (`zgame_*`, `zhost_call`, `zdc_ram`, `zthreads_selftest`, `__nj_*_clip_`, `sa_fsca/fsrra`, `__divdi3/__udivdi3`).
  Para o jogo (`game.mk`): 317 de 325 fontes únicos passam em `-fsyntax-only` (o teste não gerou objeto; as falhas são `strupr` por eu ter tirado `-nostdinc`, e `-marm`).
  Isso derruba a estimativa da F2: o trabalho é `zthreads.c`, o link com dups e `elf2mod`→DLL, não portar o código.
- `sa1g.elf` é little-endian (`readelf`); o guia (§4.3) diz big-endian. O port roda no zeebx; os docs não citam teste do `sa1g.mod` no aparelho real,
  então a dúvida do guia fica registrada, mas não bloqueia o x86 (pequeno-endian nos dois lados).
- `IHID.dll` e `hid_devices.cfg` já estão no simulador (`bin/mod/BREWSim/modules/IHID.dll`, datado de 13/08/2026, acrescentado pelo grupo).
- `AEEModGen.h` já tem o caminho x86 (`__declspec(dllexport) AEEMod_Load` quando `AEE_SIMULATOR`/`WIN32`). O port compila com `-DAEE_SIMULATOR=0`
  (a macro fica *definida*, então `defined()` é verdadeiro); na DLL é preciso rever isso e o `-D'__declspec(x)='` que apaga o dllexport.

Erros meus / lacunas encontrados:
1. Overlays e duplicatas: corrigido acima (precisa do `gen_dups`).
2. Heap: o `GEC_Device.dpk` tem `HEAPSIZE 16000000`; o guia e `zeebo-platform.md` falam em 30–32 MB. O port aloca no heap a arena `mc_arena`/`sc_arena`
   (`zlive.c`), as pilhas das threads (`zthreads.c:102`) e texturas; no zeebx o heap é 64 MB. Em DLL o código do jogo fica fora do heap do BREW
   (o `.mod` de 36 MB só pesa no aparelho), mas o resto pode passar de 16 MB. Ajustar `HEAPSIZE` para 32000000 antes da F1 e medir o uso (`app_free_min_kb`).
3. Resolução: o texto antigo de `docs/simulador-x86.md` (branch `zeebo-x86-sim`) fala em "800×480"; o `.dpk` do GEC diz `SCREEN … 640 480` e o port desenha 640x480. Vale o `.dpk`. Corrigir naquele doc.
4. GL ES sob Wine nunca foi testado: o SDK só traz o exemplo `ogles_demo_02` como fonte (`.cpp`, `.o`, `.blf`), sem DLL. Antes de F1 vale compilar esse exemplo
   (ou um applet mínimo) e ver se `OpenGLESExtension.dll` + `OPENGL32.dll` do simulador criam contexto no Xvfb/Wine. Se não criarem, a F1 muda para "applet sem GL" e o GL fica só no executável do F4.
5. O `sa1z.mif` do build tem 60 bytes e o `.bid` está em `ports/zeebo/sa1z.bid`; o `AEECLSID_SA1Z` precisa bater com o `.mif` no applet dir.
   O helloworld apareceu no menu pelo nome do `.mif`; conferir o nome que o `sa1z.mif` mostra.
6. Tempo: o simulador usa timers do Windows (~15 ms) e `GETUPTIMEMS` do host; o pacing do `app.c` (17 ms, `Z_MENU30`) não vale como medida de desempenho. Nenhum número de FPS do simulador serve ao port.
7. x87: o mingw i686 usa x87 por padrão; para igualar o ARM soft-float é obrigatório `-msse2 -mfpmath=sse` (já no plano) e conferir com `-ffp-contract=off`.
8. As estimativas de dias do plano são palpites. Com o item 1 do "Confirmado", a F2 provavelmente cai para ~1 dia (zthreads + link + dups), mas nada foi medido ainda.

## Resultado dos dois testes baratos (2026-12-04)

- Heap: `GEC_Device.dpk` agora com `HEAPSIZE 32000000` (só na pasta do simulador). Conferido na barra de status: `Memory free/committed/max = 31.6 MB / 32.0 MB / 32,000,000`.
- Applet de GL ES do SDK: compilei o `ogles_demo_02` (fontes do SDK) com `i686-w64-mingw32` (`-mno-sse -mno-sse2`, sem exceções; `GLES_1x.c` + `EGL_1x.c` + `GLES_ext.c`,
  sem `GL.c`; stubs `IGL_Init/IEGL_Init` como no Makefile do grupo) → DLL de 733 KB em `apps/ogles_demo_02/`, com o `.mif` e os `.tga`. O simulador lista "OGLES Demo 02".
  Ao iniciar, o Output do simulador mostra a cadeia inteira do applet: `AEEClsCreateInstance` → `_X_INIT` → `cube::Init` → 7 `LOADTEXTURE` → `INIT loaded` e os eventos de tecla.
  Isto prova: GEC + DLL mingw + AEEApplet + IFILEMGR funcionam; `ISHELL_CreateInstance(AEECLSID_GL/EGL)` não falhou.
  NÃO provado: o cubo não apareceu na tela do device (só o launcher). Sem `err:`/`fixme:` de OpenGL/wgl no Wine (WINEDEBUG), então não sei se o contexto foi criado
  e o quadro não é composto no Xvfb, ou se o applet nem chega ao desenho. Próximo diagnóstico: alargar a coluna do Output para ler as linhas de `SetupEGL`/`eglSwapBuffers`,
  e rodar com `DISPLAY=:0` (X real) para separar Xvfb de GL.
- Achado novo (F5): `IMediaMA5.dll` do simulador não carrega (falta `M5_EmuSmw5.dll`); sem ele o IMedia (música/vozes do port) provavelmente não toca no simulador.
- O simulador guardou o device e o applet dir (o `run.sh` já abre no menu, só falta maximizar). O applet dir está registrado como `~/Desktop/0-brewapps` (symlink para `apps/`);
  remover o symlink quebra isso — deixei no lugar.

## Execução (2026-12-04, tarde) — GL resolvido por shim; jogo ainda não roda

- Causa do crash do GL: a `OpenGLESExtension.dll` do simulador (MSVC debug) lê um ponteiro de interface `0xCCCCCCCC` no primeiro `eglGetDisplay`
  (RVA 0x9187F), depois de `EGL_Init/GLES_Init` terem retornado SUCCESS. Xvfb×Xwayland e Wine builtin×native do opengl32 não mudam nada.
- Solução implementada: `ports/zeebo-x86/glshim/zglw.c` (EGL + GLES 1.x sobre wgl). Verificado: o applet `ogles_demo_02` do SDK
  (`ports/zeebo-x86/tools/build_ogles_demo.sh`) roda no simulador com o device GEC (heap 32 MB) e o cubo texturizado gira numa janela própria do shim;
  sem `Unhandled exception`. A tela do device do simulador continua cinza (o shim não escreve no IDIB do BREW).
- Ainda aberto para o jogo: ver `ports/zeebo-x86/README.md` ("Falta"). O ponto grande é o sistema de programas/overlays (`.ovl` ARM + `gen_dups`/`gen_ovlstubs`/`gen_ovl`):
  `game.mk` linka o `sa1g` com `--unresolved-symbols=ignore-all` e os programas viram `.ovl` carregados em tempo de execução.
