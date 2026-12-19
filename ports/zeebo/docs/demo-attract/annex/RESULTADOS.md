# Resultados medidos (10/12/2026)

Tudo aqui saiu de traços `SA1TRACE v1` coletados nesta data; os traços ficam em
`~/.hermes/cache/scratch/trace/{pc,zeebo}/` (não versionados). Nada daqui vale para o Dreamcast: o G3
(DC no ryzen) não foi feito, e o PC é a referência por ser o runner nativo do projeto, que reproduz o
SH-4 (`engine/tests/dreamcast.md`), não por ter sido medido contra o console.

## R-1 Estado de cada alvo na demo 1 (Speed Highway, Sonic, `K_SONIC.BIN`, 2581 amostras)

- PC: 2580 passos, 1 tentativa, linha `E`; duas rodadas separadas idênticas bit a bit (ST-1 do PC).
- ZEEBO: o Sonic cai e a fase reinicia no passo 1430 (`smp` volta a 0); 4 tentativas em 110 s.
- As entradas gravadas (`on l r x y`) são idênticas nos dois alvos em todos os passos comparados.

## R-2 Primeira divergência, PC x ZEEBO, as seis demos (build normal do Zeebo)

Em todas o passo 0 é igual e o passo 1 já difere; classe NUMERICA (ou PARCIAL, quando mais de um
campo muda no mesmo passo).

    demo  gravação     primeiro campo no passo 1   classe
    1     K_SONIC      cy                          NUMERICA
    3     K_MILES      cx                          NUMERICA
    5     K_KNUCK      cx                          PARCIAL
    7     K_AMY        py                          PARCIAL
    9     K_E102       vy                          NUMERICA
    11    K_BIG        vy                          NUMERICA

No PC as demos 1, 3, 7, 9 e 11 terminam em 1 tentativa; a 5 (Knuckles) reinicia 20 vezes e não termina.
O `engine/tests/dreamcast.md` (seção Playback and geometry) registra o mesmo no console: cinco demos
chegam ao fim e Knuckles reinicia, "on both the release build and the original disc". No Zeebo a 5 chegou
ao fim na 1ª tentativa (1599 passos), o oposto do PC: a diferença de aritmética tira umas demos do
trilho e pode pôr outra nele.

Demo 1, ordem em que cada campo diverge (PC x ZEEBO normal): câmera `cy` no passo 1, `cx` no 2; jogador
`py`/`vx`/`vz` nos passos 30-31; flags `fl` no 589; `rand` (`rn`) no 640; modo `md` no 763; máquina
de estados `sm` no 937. A queda do passo 1430 é a consequência.

## R-3 Localização do passo 1 (sondas `P`, `ports/trace/sa1_trace.c`, `src/camera/camera.c`)

Sondas `cm0/cm1/cm2` no passo da câmera, iguais nos dois alvos (mesmo código-fonte). No passo 1 as
entradas (`cm0`) são idênticas e `camera_step_manual` (`src/camera/modes.c:406`) produz

    target.y = player.y + eye_height + distance * RISE
    (player.y = -10, distance = 50, RISE = 0,06F; eye_height não foi registrado, os valores abaixo
     batem com eye_height = 7)

    PC (rodada com FMA, arredonda p/ zero)    b3900000   -6,7e-8
    PC sem FMA, arredonda p/ zero             b4800000   -2,4e-7
    ZEEBO                                     00000000

Três valores para a mesma expressão. O PC roda com o FPSCR do jogo (arredonda para zero e zera
denormais, `engine/native/runner.c:179`) e compila o jogo com o passe `tools/floats.py --shc` e
`-mfma -ffp-contract=on` (`engine/mk/native.mk:151-163`: o que o SHC funde em FMAC, o PC funde). O ARM11
do Zeebo é soft-float, arredonda ao mais próximo e compila com `-ffp-contract=off`.

## R-4 Ablações (uma variável por rodada)

    rodada                                              primeiro desvio contra o PC de referência
    ZEEBO normal x PC                                   passo 1 (cy)
    A1 ZEEBO: FMAC/FIPR/FTRV/FSRRA exatos na demo       passo 1 (traço idêntico ao normal, nenhum efeito)
    A2 ZEEBO: A1 + njUnitVector, njCalcPoint,
       njInnerProduct, njScalor, njScalor2 exatos       passo 1 (muda a partir do passo 2)
    PC, ao mais próximo, sem FMA ("NOFMA")              passo 2 (cy, 1 ulp)  [PC deixa de arredondar a zero]
    PC, ao mais próximo, sem FMA, sem passe SHC         passo 2 (cy, 1 ulp), `rn` só diverge no 913
    A2 x PC (ao mais próximo, sem FMA, sem passe SHC)   passo 30 (vx)

Leitura: arredondamento (para zero x ao mais próximo) e fusão FMAC explicam o passo 1; a exatidão das
ajudas vetoriais (FIPR + FSRRA do SH-4 contra soma simples + `zmath_rsqrtf_fast`) explica o passo 2
(o modo `camera_step_point` chama `njUnitVector`); o que sobra aparece no passo 30 e não foi
localizado. O passe de constantes do SHC (`NOSHC`) não mudou o primeiro desvio.

## R-5 O que NÃO foi feito

- A causa do passo 30 em diante (primeira diferença de `vx` do jogador) não foi localizada.
- Nenhuma correção foi aplicada ao Zeebo de produção: a ablação A2 só liga com `ZEXACT=2` num build de traço.
  Um conserto de verdade pede arredondamento a zero com descarte de denormais nas rotinas de soft-float
  (`__aeabi_fadd/fsub/fmul/fdiv`) e fusão em FMAC onde o SHC funde; o custo no ARM11 não foi medido.
- Sem traço de DC (G3): o PC faz de referência.
- O PC com FMA do passo 30 ao fim não foi comparado com o Zeebo A2 passo a passo.
- Imagens: o PC gera um PNG por quadro com `play --headless RAIZ --pictures DIR` (testado, uma imagem
  da Speed Highway conferida); o zeebx tem `--dump-gl=DIR`; o emparelhamento imagem-passo não foi feito.

## Rodada de 11/12 (correcao no Zeebo, demo 1 / K_SONIC)

Referencia: PC nativo (`d1_1`, com fusao) e PC sem fusao (`nf1_1`). Zeebo = build de investigacao
`ZMAT=1 ZFLOATS=1 ZRZ=2 ZEXACT=2 TRACE=1 TRACE_DEMO=1` (o build de producao nao foi alterado por esta rodada).

Cadeia de causas achadas, na ordem em que cada uma deslocou o primeiro desvio:

1. Arredondamento a zero (FPSCR do SH-4) + fusao: `ZRZ=1/2` (zrz.c, soft-float RZ sem denormais) e `ZEXACT=2`
   levam o primeiro desvio do passo 1 ao passo 30.
2. `njCalcVector`/matrizes moram no applet, que nao passava pelo `--wrap` do ZRZ: o wrap entrou nos dois links do
   applet (`game.mk`). O desvio de `vx`/`vz` do passo 30 sumiu; ficou so `py`.
3. **Literais decimais dos dados da fase.** `build/gen/*/content.c` (212 arquivos) grava posicoes como `-1350.6219F`;
   o SHC le o literal truncando para zero (`c4a8d3e6`, igual ao disco), o GCC ao mais proximo (`c4a8d3e7`).
   Sondas `ob`/`t0..t5` (carga da malha) mostraram `pos.y` ja 1 ulp diferente. Com `content.c` compilado pelo passe
   do SHC (`ZFLOATS=1`, `touch build/gen/**/*.c`), o passo 30 passa a bater por inteiro: o primeiro desvio vai
   para o passo 31, campo `cy` da camera, classe NUMERICA (1 ulp; o Zeebo, `404a4a58`, coincide com o PC sem fusao).
4. **Passo extra por tempo real.** `stage_run_action` (stage.c:2597) da um passo extra a um quadro quando
   `timer_elapsed() >= limite`. No PC o TCNT1 e memoria so de escrita (nenhum tempo passa); no Zeebo
   (`ztmu_tcnt1_ref`, zsys.c) o tempo real passa, entao a fase de `frame_step` na amostra era invertida
   (sonda `fs`: PC 0,1,0,1; Zeebo 1,0,1,0) e o contador de bolhas (`bubbles_step`) decrementava um passo antes, o que
   mudava o numero de `rand()` no passo 82. Na demo o contador agora fica no valor escrito, como no PC.
   Resultado: a fase bate e o primeiro desvio de `rn` vai do passo 82 ao **passo 740** (`b77` PC, `b78` Zeebo).

Estado apos o item 4 (contra PC sem fusao): primeiro desvio smp=92 `vx`/`vz` 1 ulp; contra PC com fusao: smp=31 `cy`.
Ainda aberto: causa do `rn` no passo 740, 1 ulp em `vx` no passo 92, fusao em FMAC (camera), custo no ARM11.
Cuidados: `JOBS=2` ao recompilar tudo (com `-j8` os `content.c` grandes estouram a memoria e o link e morto).
Flags novas: `ZMAT=1` (njTranslate/njScale/njDetMatrix/njInvertMatrix do SDK no lugar das de zfpu.c; sem efeito
no traco), `ZRZ=2` (RZ sempre ligado, so investigacao).

## G3 – Dreamcast (2026-12-11): BLOQUEADO, sem traço DC

Nenhum traço DC, nenhuma captura ST-8 foi produzida. Evidência do levantamento no ryzen (ssh ryzen.local, chave do usuário, acesso OK):

- `df /mnt/200GB`: 188G, 174G usados, **4,3 GB livres** (antes e depois; nada foi escrito, nada apagado; CON-3 mantido).
- **Flycast autônomo ausente**: `find / -xdev -iname 'flycast*'` só acha o núcleo libretro (`~/.config/retroarch/cores/flycast_libretro.so`, RetroArch 1.22.2) e configs. Não há binário `flycast` com `-config Debug:SerialConsoleEnabled=yes` (D-4/E-15); a afirmação do README de "Flycast já compilado" não se confirma. Via libretro não há saída do SCIF em stdout; o GDB do Flycast (alternativa E-15) também não está disponível. Compilar o Flycast exige download de fontes e dependências gráficas (rede, espaço).
- **Toolchain SH-4**: não há `sh-elf-gcc` no PATH nem em `tools/sh-elf` do clone local; existe `sh-elf-gcc 16.2.0` em `/mnt/200GB/sonic-adventure-2-zeebo/tools/sh-elf` (1,2 GB, do projeto SA2), reutilizável via `SH_ELF=`. `tools/sh4zam/` ali está **vazio** (o `make dc` busca SH4ZAM por download).
- **Transporte DC do traço não existe**: `ports/trace/sa1_trace.c` declara `sa1_trace_out` e só comenta "DC (SCIF)"; não há implementação SCIF (A-12/A-13 não testáveis) nem gancho de reprodução da gravação K_SONIC no build DC.
- Sem Flycast+SCIF também não há captura do original (ST-8/LF-12 não decididos); A-4 (determinismo) e A-5 (GCC≡original) seguem **PARCIAL/não medidos**. AT-2 continua com o PC como referência.

Próximos passos: (1) obter/compilar Flycast standalone fora do ZFS (< 1 GB de margem: liberar espaço com autorização); (2) baixar SH4ZAM; (3) implementar `sa1_trace_out` por SCIF sob `#ifdef SA1_TRACE` e o gancho de demo no DC; (4) rodar duas rodadas, trace_diff.py contra `d1_1`/`nf1_1`; (5) capturas nos marcos 300/900/1500/2100/2580.

## Rodada de 11/12 (tarde): fusão em FMAC (ZFMA) e ajudas vetoriais do SDK (ZMAT=2)

Medida contra o PC com fusão (`d1_1`), demo 1, build de investigação `ZMAT=2 ZFMA=1 ZFLOATS=1 ZRZ=2 ZEXACT=2`:

| Passo | Primeiro desvio | Causa |
|---|---|---|
| antes (ZRZ + literais + TCNT1) | smp=31, `cy` (1 ulp) | `camera_step_point`: `pos.y = target.y + distance*direction.y` é uma FMA no PC |
| ZFMA com o `fmaf` antigo | smp=31 (igual) | o link usava `ninja/fmaf.c` (`a*b+c` separado): o `integrate.py` enfraquece o símbolo do jogo e vence o do applet |
| `fmaf` exato (`INTEGRATE_DROP += fmaf` com ZRZ) | smp=100, `vx` (1 ulp) | `njCalcVector` de `engine/dc/ninja` (SH4ZAM SW, float comum) em `player_turn_back`: sonda `tbk.out` difere com a entrada igual |
| `njCalcVector` do SDK (FTRV/FIPR exatos; `ZMAT=2`: `INTEGRATE_DROP += njm-njCalcVector`) | **jogador igual ao PC até smp=535** (`px..vz` primeiro desvio em 536); câmera `cy` em 283 (2 ulps); `rn` em 1228; **a demo 1 completa os 2580 passos numa tentativa (E=sim)** | a investigar |
| `modules/` e `events/` recompilados (os `.o` eram de 10/12, sem a passagem de floats nem o plugin: literais de caminhos como `-364.3634F` ficavam no arredondamento ao mais próximo) | **primeiro desvio smp=638** (`vx`/`vz`, 2 e 1 ulps); câmera igual até 673; `px/py/pz` 662-671; `rn` 1228; demo completa os 2580 passos | próximo: janela 636-638 no jogador |
| `ZMAT=2` também com `njRotate*`, `njMultiMatrix`, `njOuterProduct`, `njUnitMatrix` do SDK (`INTEGRATE_DROP` dos `njm-*` SH4ZAM SW) | **demo 1 (`K_SONIC`): 2580 passos IGUAIS bit a bit, PC x Zeebo (`trace_diff`: idênticos)**, E=sim, 1 tentativa | falta: as outras 5 demos, custo no ARM11, build de produção |

- Plugin GCC `ports/zeebo/tools/gcc-zfma/zfma.cc`: refaz o `-ffp-contract=on` do GCC como `fmaf`, só nas fontes r26/r32 do SHC. Contra o GCC com FMA de verdade (`-mfpu=vfpv4`): 205 `.i`, 1543 FMAs, 3 funções com contagem diferente (duas por duplicação do otimizador, `iron_ball_step` por hoist). Regras do front end reproduzidas: `Float*Float + 0.5F` não funde, `Float*Float + Float` funde; com dois produtos tenta-se o primeiro e depois o segundo; `x*1.0F` é dobrado antes.
- `zrz_fmaf` (`zrz.c`): FMA exata com arredondamento a zero, resultado minúsculo a zero; 20M triplas contra o FMA do SSE com RZ+FTZ: 0 falhas; mutantes mortos (o sobrevivente é equivalente).
- `fmaf` do `zrz_wrap.S`: exato durante a demo (ou sempre com ZRZ=2), `fmul`+`fadd` fora dela.
- `ZMAT=2` (18 funções vetoriais do SDK/asm2c em vez das nativas sem FIPR/FSRRA) não mudou o traço sozinho; fica como opção de investigação.
- Custo no ARM11 ainda não medido.

## G3: trace do Dreamcast (Flycast)

Executado no ideapad (11/12). **Sem traço DC: o build `TRACE=1 TRACE_DEMO=1` trava antes de emitir qualquer byte pelo SCIF.**

- Binário: `flycast-bin` (b23179cf) copiado do ryzen; faltava `libminiupnpc.so.21` (só há `.so.18`): copiada do ryzen para `~/.hermes/cache/scratch/g3/lib` e usada via `LD_LIBRARY_PATH` (sem sudo). `1ST_READ_trace.BIN` sha256 conferido (c7a6d741...).
- Disco: `make dc-disc` não foi usado (exige manifesto de todas as imagens). Usado `gdi rebuild` (`tools/gdi`, compilado em scratch) sobre `orig/sa1jp.gdi` com `--replace 1ST_READ.BIN <trace> --place 1ST_READ.BIN 545843` (mantém o último setor do original); disco em `~/.hermes/cache/scratch/g3/disc`.
- Flycast sob Xvfb (`run.sh`; `emu.cfg` com `[Debug] SerialConsoleEnabled = yes`, BIOS do RetroArch). **Controle: o disco original boota** (logo SEGA, abertura com Amy), logo o Flycast/GL/BIOS funcionam.
- Disco com o 1ST_READ de traço: logo "PRESENTED BY SEGA" e, em <10 s, tela de crash do próprio jogo: `CRASH 00000180 PC 8c61af00 PR 8c6b0044 SR 60000000 MODE 8`. Nenhuma escrita em SCIF_SCFTDR2 (log de debug do Flycast: só o SCIF_SCBRR2=ff do BIOS), nenhuma linha `#SA1TRACE`.
- Causa (do ELF): `movie_play` (0x8c0e22cc) lê MOVIE.BIN em `r9=8c61af00` e faz `jsr @r9`; neste ELF 8c61af00 está dentro de `.data` (`_robo_shoulder_plus_x_normals`; `.data` 8c198000..8c63a408, `.bss` até 8c8f77e0), não no overlay livre do original. O overlay colide com os dados do build GCC (ou o MOVIE.BIN lido não é o esperado). Diagnóstico não confirmado em depuração; é um defeito do build DC, não do traço.
- Tentativa de contorno só no binário em scratch (NOP no `jsr @r9`, `1ST_READ_trace_nomovie.BIN`): o console fica em reset do sistema a cada ~5 s (HOLLY system reset); sem traço.
- Resultado: sem trace DC; sem diff DC x PC; determinismo (A-4) e DC≡Zeebo não medidos. Próximo: mover o buffer do overlay de filme (`movie_entry`/região de MOVIE.BIN) para fora de `.data`/`.bss` no build DC (ou pular o filme na demo), em `src/`/`ports/` (fora do escopo desta tarefa), e repetir `run.sh`.
- Artefatos: `~/.hermes/cache/scratch/g3/{run.sh,run2.sh,disc,disc2,t0,t1,t2}` (logs, capturas).

### G3-D (ideapad, 11/12): crash do filme resolvido; sem traço por SCIF

Cópia: `git worktree` em `~/.hermes/cache/scratch/g3/repo` (HEAD 9251cd1), toolchain `sh-elf` 16.2.0 copiada do ryzen para `~/.hermes/cache/scratch/g3/sh-elf`, `nice -n 19 ionice -c3 make ... -j2`.

- **O crash de `movie_play` (PC 8c61af00) não era colisão do overlay com `.data`: era o disco.** O G3-C trocou só `1ST_READ.BIN` num disco de SHC; o 1ST_READ GCC chama os módulos/MOVIE.BIN/LOADER.BIN do SHC, que têm outra ABI e endereços. Com o disco completo de `make dc-disc` (todas as imagens GCC, em `build/dc/disc/`) o jogo boota no Flycast sem nenhum pulo do filme: logo SEGA, título, abertura (filme), Amy no convés, demo de Speed Highway com HUD (capturas em `~/.hermes/cache/scratch/g3/t5,t12`). Nenhuma alteração em `movie.c` foi necessária (a tentativa de pular o filme foi descartada). Com o disco só-1ST_READ o GCC cai antes (`CRASH 000000e0 PC 41474553`, retorno para o texto "SEGA" do IP.BIN), confirmando a causa.
- **Correção de código (só afeta o build de traço):** `modules/stg04/path_camera.c` definia `PCPROBE` com `trace_probe` sob `SA1_TRACE`; no DC a imagem stg04 não liga esse símbolo e `make dc` falhava no `spec` ("stg04: 1 names nothing binds: untabled 1 (trace_probe)"). Agora `PCPROBE` é vazio sob `DREAMCAST` (o build DC normal já o tinha vazio; o PC não muda).
- Também foi preciso `TRACE=1 make dc-order` (o `order.txt` do build normal não serve para o de traço; `order.txt`/`kernel.txt` regenerados não foram commitados) e `make dc-disc` com `TRACE=1 TRACE_DEMO=1`.
- **Bloqueio real: nenhum byte do SCIF chega ao stdout do Flycast.** Com o disco completo, a demo roda (Speed Highway com HUD a partir de ~53 s), mas `serial.log` fica só com as 18 linhas de log do Flycast (1705 bytes), idêntico entre execuções. Provas de que não é o jogo: sondas temporárias (revertidas) `sa1_trace_out("DBGMAIN")` no `main`, a cada 600 `pad_scan` e a cada 120 `trace_step` também não saem; o disassembly de `sa1_trace_out` no ELF confere (SCSCR2 0xffe80008=0x20, SCFCR2, SCBRR2, SCFTDR2 0xffe8000c). Do lado do Flycast: com `Debug:SerialPTY=yes` (na linha de comando e no `emu.cfg`) o `strace` não mostra `open("/dev/ptmx")` nem a mensagem "Pseudoterminal is at", e `Debug:GDBEnabled=yes` não abre a porta 3263; ou seja, o `setupPtyPipe()` não instala o pipe neste binário (`flycast-bin`, b23179cf) ou as opções `Debug.*` não chegam a ele. Execução sob pty (python `pty`), `stdbuf -o0` e `Verbosity=0` não mudaram nada. O binário está sem símbolos, sem `sh-elf-gdb`. Próximo passo: compilar o Flycast do ryzen com `Debug.SerialConsoleEnabled` verificado (ou um `printf` em `PTYPipe::write`/`setupPtyPipe`), ou provar o SCIF com um programa mínimo de DC.
- Resultado: sem traço DC; sem diff DC x PC; determinismo (A-4) e DC≡Zeebo não medidos. Artefatos: `~/.hermes/cache/scratch/g3/{t3..t12,run2.sh,run3.sh,ptyrun.py,gdbq.py,order_trace.txt,kernel_trace.txt}`.

## ZMOT=exact: demos 9 e 11 identicas ao PC (11/12)

Causa do desvio da demo 9 (E-102): o port Zeebo remenda a animacao esqueletica (`tools/gen_patch.py`: `njMotSrc.c`,
`njMotLinkSrc.c`, `pose.c`, `action.c`, `action_link.c`) para o ponto fixo Q16 de `zmotion.h` (`zmot_lerp_i32`, tabela
1/span), otimizacao do ARM11 sem VFP. Os angulos saem 1-2 unidades de `Angle` diferentes do float do jogo (passo 32 da
demo 9: 6846 no PC, 6844 no Zeebo) e, no E-102, a matriz do no do canhao entra em `consts.height` (`e102.c:2647`), logo na
colisao. Sondas `la/ca/sa/lk/lb/lc/lw` nas funcoes do SDK ficaram vazias porque o Zeebo nao as executa.

Teste: `ZMOT=exact` (so investigacao; `game.mk` + `gen_patch.py` zeram os remendos desses 5 arquivos; selo `.zmot_*`
refaz os fontes remendados ao trocar o modo). Flags: `ZMOT=exact ZMAT=2 ZFMA=1 ZFLOATS=1 ZRZ=2 ZEXACT=2 TRACE=1 TRACE_DEMO=n`.
- demo 9: 2038 passos identicos ao PC bit a bit; demo 11: 4362 passos identicos (1 tentativa cada, E=sim).
Falta: demos 3/5/7 com ZMOT=exact, e a correcao de producao (caminho exato so durante a demo gravada) com custo no ARM11.
### G3-E (ideapad+ryzen, 11/12): traço DC obtido pelo SCIF, demo 1 completa

- Causa de "nenhum byte no stdout": o pipe do Flycast só repassa com SerialConsole/PTY; o jogo escreve no SCFTDR2 normalmente.
  Patch de diagnóstico (`flycast-scif-dump.patch`, só no checkout Flycast do ryzen, b23179cf): com `SA1_SCIF_OUT=arq` grava
  incondicionalmente cada byte de SCFTDR2; com `SA1_SCIF_LOG=arq` grava SCSMR2/SCBRR2/SCSCR2/SCFCR2 e contadores
  (bytes descartados/TE=0/FIFO cheio = 0 em 1,3 M bytes; sem stalls detectados). Não foi preciso mexer em TDFE nem no baud.
- Rodada: `g3/run4.sh SAIDA 150` (xvfb, disco de traço, binário strip `g3/flycast-diag`). A demo 1 completa (2580 passos, `E seq=2580`)
  chega em <150 s.
- Traços: `~/.hermes/cache/scratch/trace/dc/dc_1.trace` (+ `scif_run{1,2}.out`, `r13/`, `r14/`). `extract_serial.py`: 2580 T, E=sim, ok.
- Determinismo (A-4): 2 rodadas, traços byte a byte IDÊNTICOS (`cmp`).
- DC x PC (e x Zeebo, que é idêntico ao PC): DIVERGE no passo 0, campo `rl` (PC 0 / DC 0x5f55), classe ESTADO_INICIAL
  (sem diferença de entrada). Primeiras divergências por campo: rn smp=82 (a5 vs a3); fl 752; cx/cy/cz/ca 650; px/py/pz/vx/vy/vz 661-663;
  ax/ay/az 661-743; md 1029. on/l/r/x/y/rs/sm/cc iguais em todos os passos.
- Leitura: entradas e fluxo iguais; `rl` já difere no passo 0 (estado inicial do DC, provavelmente semente/contador de relógio, não física);
  a física só se afasta por volta do passo 650 (câmera primeiro). Confiança média: o traço DC é determinístico e íntegro (A-4 ok),
  mas a causa de `rl`/`rn` (e se a divergência 650 vem dela ou de FPU SH-4 x x86) ainda não foi isolada (A-12/A-13 abertos).

### G3-F (ideapad, 11/12): traço DC com TCNT1 pinado (1be93ea); DC ≡ PC ≡ Zeebo exceto `rl` no passo 0

- Disco: `rm -rf build/dc; TRACE=1 make dc-order; TRACE=1 TRACE_DEMO=1 make dc-disc` (HEAD 1d70a65). **Armadilha:** o `make` não rastreia `TRACE_DEMO`; os objetos que o `dc-order` compilou sem `TRACE_DEMO` (aqui `timer.o`) foram reaproveitados e o pino do TCNT1 NÃO entrou na 1ª imagem (o ELF ainda lia 0xffd80018). Para o build de traço apague `timer.o`/`title.o` (ou `build/dc`) depois do `dc-order`, ou rode `dc-order` já com `TRACE_DEMO=1`. Verificação: `sh-elf-objdump -d build/dc/src/system/timer.o | grep -c ffd80018` = 0.
- Rodada com o disco sem o pino (só objetos errados): traço idêntico ao G3-E (diferença só em `#commit`), divergências iguais (rn 82, física 650/661...).
- Rodada com o pino: `trace/dc/dc2_1.trace` (2580 T, E=sim, ok); 2 rodadas (`run4.sh`, 150 s) byte a byte IDÊNTICAS → A-4 ok. Brutos: `trace/dc/scif_f_run{1,2}.out`.
- Diff DC x PC (`--partial --classify --per-field`) e DC x Zeebo: **única divergência `rl` no passo 0** (PC/Zeebo 0, DC 0x2f5c); `rn rs md fl px..vz cx..cc ax..az` e entradas iguais nos 2580 passos. Classe ESTADO_INICIAL.
- Causa de rn 82 / fl 752 / câmera 650 / física 661+ / md 1029: **o TCNT1 do console** (relógio livre em `timer_elapsed()` do `stage_run_action`: o passo extra `frame_step==1 && timer_elapsed()>=limit` ocorre conforme a duração do frame, muda a fase de `frame_step` e os `rand`). Pinado como memória (o que o PC/Zeebo fazem), toda a cascata some. Ou seja, nem FPU SH-4 (FMAC/FSRRA/denormais) nem conta: a física do Flycast bate bit a bit com o PC em 2580 passos. A diferença é de ambiente (tempo real do hardware).
- `rl` = `trace_rand_last` (`sdk/runtime/rand.c`, último valor de `rand()` desde o boot, 16 bits); `sa1_trace.c` zera só `rs` (srand_calls) ao iniciar o traço, não `rl`. O PC inicia direto na demo (nenhum rand antes → 0); no DC o jogo passa por logo/título/filme e chama `rand()` antes (valor 0x5f55 no 1º disco, 0x2f5c neste: muda com o layout/duração do boot, é constante entre rodadas do mesmo disco). Estado de sessão do boot, não física: **diferença legítima de ambiente**; o `rn` (contagem desde o `srand(0)` da demo) e todos os `rand` seguintes são iguais. Sugestão (não aplicada): zerar `trace_rand_last` junto com `rs` no início do traço para o diff dar IGUAL.

## Correcao no Zeebo: as 6 demos identicas ao PC, custo medido (11/12)

Configuracao final (so durante a demo gravada; fora dela o jogo segue o caminho rapido):
`ZMAT=2 ZFMA=1 ZFLOATS=1 ZRZ=1 ZEXACT=2` + animacao esqueletica exata em runtime (`zmot_exact()`, `zmotion.h`: t por FSRRA^2 e lerp de
Angle em float; Q16 fora da demo). Validacao com `TRACE=1 TRACE_DEMO=n` contra os tracos do PC (`trace_diff --partial`):
- demo 1: 2580 passos identicos; demo 3: 3277; demo 7: 2732; demo 9: 2038; demo 11: 4362 (1 tentativa, E=sim).
- demo 5: sem diferenca em nenhum passo que existe nos dois tracos (14401 do PC, 19 tentativas completas + 418 passos da 20a);
  o PC e o Zeebo cortam sem E (a demo 5 reinicia em loop), entao o veredito e "igual no trecho comparavel".

Dreamcast (G3): demo 1 e demo 3 identicas ao PC bit a bit (so `rl`@0 na demo 1, rand do boot do console). A demo 5 do DC
roda 83174 passos em 114 tentativas sem E (nao avanca para 7/9/11), e o `TRACE_DEMO=n` do DC tocou a demo 1: pendente.

Achado do custo (`zeebx bench`, instrucoes ARM11 por quadro GL, mesmo conteudo nos dois lados):
- fora da demo (300 s virtuais, 9091/9092 quadros): A (producao atual) 426 mil; corrigido (ZRZ=1) 457 mil: +7,3%.
- ZRZ=2 (arredondamento a zero sempre): 686 mil vs 445 mil em 45 s: +54%; por isso a producao usa ZRZ=1 (RZ so na demo).
- dentro da demo (TRACE_DEMO=1, 150 s, ambos com o overhead do traco): 16,6 M vs 9,8 M por quadro: ~+6,8 M instrucoes
  por quadro (~13 ms a 528 MHz). Estimativa: o traco entra nos dois valores e a contagem de quadros mistura demo e pos-demo.

Armadilhas de build: o make nao rastreia ZMAT/ZFLOATS/ZFMA/ZRZ/TRACE: trocar qualquer uma exige apagar `build/zeebo/game`
(touch nos .c nao refaz `asm.o`, do integrate.py: "multiple definition of njTranslate"). `ZRZ=1` travava no boot: o desvio
condicional de `sqrtf` ia para `__real_sqrtf`, que nao existe no link (apos --wrap) e resolvia para o proprio wrapper;
`sqrtf` agora e sempre o de arredondamento a zero. `ZRZW=1/2` (so investigacao) isolou isso.

### Builds de release (11/12, AUDIO=1, sem TRACE/PROF; 0 simbolos `trace_` nos dois)
- normal (sem flags): `sa1g.normal.new.mod` `a1f967655fb8065f…`. O hash mudou em relacao a `4ecbf92492bdbef5…` (que segue
  guardado em `sa1g.normal.mod`) por mudancas de producao desta investigacao: `zsys.c` segura o TCNT1 durante a demo
  (`ztmu_tcnt1_ref`). Mesmo comportamento fora da demo: zeebx `bench` 45 s = 17593 M instrucoes, 1327 voltas, 1325 quadros GL nos dois.
- demo exata: `sa1g.demoexact.mod` `e92d33fd7ad9cfea…` (`ZMAT=2 ZFMA=1 ZFLOATS=1 ZRZ=1 ZEXACT=2`). zeebx `bench` 120 s com o
  titulo de depuracao: 49205 M contra 49203 M instrucoes do normal, mesmos 3556 quadros (a demo nao entra nessa janela).
- `build/zeebo/sa1g.mod` restaurado para o normal novo. Pendente (nao feito): o `make dc` normal (`NONMATCHING && !DREAMCAST` em
  `src/draw/model.c`), a comparacao DC x PC da demo 5 ignorando `rl`, o `TRACE_DEMO` que nao forca a demo no DC (7/9/11 no DC), e
  as imagens de 0,5 s (opcao 2).

### G3-G (14/12, ideapad+ryzen): DC demos 7, 9 e 11 pelo SCIF; imagens de 0,5 s (opcao 2)

- **Causa do `TRACE_DEMO` nao forcar a demo no DC**: `dc.mk` passava `-DSA1_TRACE_DEMO=N` mas nao `-DSA1_DEBUG_TITLE=0`, e o
  gancho fica em `title_setup()` (`src/progress/title.c:693`), que so e alcancado no caminho do titulo de depuracao. Corrigido
  em `dc.mk`. Trocar a demo nao pede rebuild completo: apagar `build/dc/src/progress/title.o` e `build/dc/src/system/timer.o`,
  `TRACE=1 TRACE_DEMO=N make dc-order` e `make dc-disc` (os ~7061 objetos ficam; `dc-order` refaz as tabelas de `1st_read` e o
  `dc-disc` religa as 254 imagens, verifica e publica o BIN).
- **Flycast no ryzen**: `run_flycast_until.sh` (para quando a linha `E` aparece; o Flycast ignora `TERM`, encerrar com `INT`).
  ~4,4 passos/s nas demos 7 e 9 e ~10,5 na demo 11 (xvfb/llvmpipe, 640x480). Config 320x240 testada e descartada (mais lenta,
  ~3/s). A captura da demo 7 em 600 s (`runs/dc_d7d`) gerou 4909 linhas T em 2 tentativas; a 1a (`dc7_1.trace`) tem 2732 passos
  com `E=sim`.
- **DC x PC (`trace_diff.py --ignore rl`)**:
  - demo 7: `dc7_1.trace` 2732 passos, E ok, `#demo=7 #stage=12 #char=5 #rec_hash=d4f1053051ba1f78`;
    `identicos: 2732 passos ... bit a bit (menos rl)`.
  - demo 9: `dc9_1.trace` 2038 passos, E ok, `#demo=9 #stage=2 #char=6 #rec_hash=11e48d34b18a40a1`;
    `identicos: 2038 passos ... (menos rl)`.
  - demo 11: `dc11_1.trace` 4362 passos, E ok, `#demo=11 #stage=1 #char=7 #rec_hash=0a5b2f8e36f6b97d`; **DIVERGE no passo
    3875** (tentativa 0): primeiro campo `ay` (DC `aefb`, PC `aefc`, -1 unidade), depois `vx/vy/vz` (3998/13/445 ulps);
    contexto 3872..3874 iguais. Classe PARCIAL (`NUMERICA_OU_LOGICA`); demos 1, 3, 7 e 9 seguem identicas bit a bit.
  - demo 5: `dc5_1.trace` 14410 passos em 20 tentativas, sem `E` (corte por tempo; ultima linha `T` parcial aparada em
    `scif_clean.out`), `#demo=5 #stage=5 #char=3 #rec_hash=b1df276d235664a1`; nos 14410 passos comuns com o PC (17955
    passos, 25 tentativas) nao ha diferenca ignorando `rl`; veredito "igual no trecho comparavel" (a demo reinicia em loop,
    mesma ressalva do Zeebo).
- **Imagens de 0,5 s (opcao 2)**: 86 pares PC x Zeebo em `SSD500/sa1-demo/images/demo1/` (`pc_XXXX.png`, `zb_XXXX.bmp`,
  `index.tsv`), smp 0,30,...,2550 (2 passos por quadro, 30 fps). Mapeamento verificado em 7 pontos: arquivo do dump (1-based) =
  246 + smp//2 (indice zero-based = 245 + smp//2); PC `pic-NNNN-tTICK.png` com NNNN=242+smp//2 e TICK=110+smp. Gerador:
  `ports/zeebo/tools/demotrace/make_images.py` (base automatica por casamento em 80x60 cinza; sondas 300/900/1500/1800, vota
  so as confiaveis; testes em `test_demotrace.py`). Dump: rodada zeebx de 80 s virtuais (`gl/zb_d1_force80`, 1949 BMPs) com o
  build Zeebo forcando demo 1 via TRACE=1 TRACE_DEMO=1 DEBUG_TITLE=0 sobre os objetos do build demoexact (so title/main/trace
  refeitos; `build/zeebo` restaurado do backup depois, demoexact sha `e92d33fd7ad9cfea…`). Conferido visualmente em smp
  0/1200/2400: mesmos timers (1:53, 21:53, 41:53) e aneis; texto do HUD em PT-BR no Zeebo x JP no PC e pequenos deslocamentos
  de camera sao esperados (diff cinza 80x60 mediana 17,5 nos 86 pares).

### G3-H (15/12, madrugada): attract natural do GDI JP original vs PC/Zeebo; causa do fundo preto (kmSetBackGroundPlane)

- **Referencia original capturada**: Flycast com o GDI JP original (`orig/sa1jp.gdi`, sem patch de trace) + `flycast-capture`,
  `record:rawvid` via FIFO para x264 CRF20 e audio emulado (`SA1_AUDIO_DUMP`, `SA1_VIDEO_MARKERS`). Saida em
  `SSD500/sa1-demo/videos/orig_jp/run1/`: `capture_video.mp4` (640x480, 30 fps, 39142 quadros, 1304.733 s), `audio.raw`,
  `video_markers.tsv`; amostras JPG 2 fps em `live_ref/` (ate 00:23). O capture foi encerrado com SIGINT as 00:23:54 (rc=137 no
  wrapper `timeout`, mp4 finalizado e ffprobe valido).
- **Sequencia natural do original JP (vista nas amostras e por casamento de imagem com os videos PC)**:
  1. boot + evento 0 (dialogo Tails/Sonic/Amy na Egg Carrier) -> demo 1 (Sonic, Speed Highway) ~24-67 s da captura live;
     os quadros casam com `pc/demo1.mp4` (faixa PC 0..1244; MAD mediano ~7,5, minimo 2,6, picos ate 22 em
     transicoes/particulas).
  2. logo/titulo ~84-90 s; evento 2 (Mystic Ruins) ~100-176 s; demo 3 (Tails, Ice Cap snowboard) **178.5-233 s**.
     Casamento quadro a quadro com `pc/demo3.mp4`: live 178.5 s -> PC frame 0, live 233 s -> PC frame 1625; MAD mediano
     6,3 (min 1,2; picos ate 24 em transicoes de nevoa/particulas). O trecho final da Tails junto a cerca (44-54 s) e
     igual no original: nao e regressao.
  3. logo/titulo ~242-255 s; evento 4 (Mystic Ruins) e demo 5 (Knuckles, Red Mountain) a partir de ~305 s.
     O original **entra em loop de GAME OVER**: Knuckles cai, aparece GAME OVER, a demo reinicia e repete indefinidamente
     (305-1070 s+), sem nunca avancar para as demos 7/9/11. Os quadros casam com `pc/demo5.mp4` nos varios ciclos
     (MAD mediano 2,5; min 0,4; picos ate 8,7 nas trocas de tentativa); bate com `engine/tests/dreamcast.md`
     ("Knuckles restarted after 1,046, 654 and 654 samples on both the release build and the original disc"). Portanto o
     "Knuckles caindo toda hora" e comportamento do disco original, nao regressao do decomp/port. Consequencia: demo 7
     (Amy), demo 9 (E-102) e demo 11 (Big) nao sao alcancaveis pelo attract natural; foram verificadas a parte
     no run_skip5 (abaixo).
  4. A demo 11 no PC e uma pescaria normal: linha 25 m -> 4 m, peixe aparece ~20 s, termina ~60 s e Big anda; nao ha
     teleporte no trace (posicao constante de 8-59 s e o estado de pesca, md=21/23/24).
- **Bug real do Zeebo (demo 3, fundo preto no lugar do claro)**: `ports/zeebo/zkamui.c` tinha `STUB(kmSetBackGroundPlane)` e
  `zscene_game_frame()` em `zstrip.c` sempre limpava `glClearColor(0,0,0,1)`. A Ice Cap act 2 chama
  `njSetBackColor(0xcccccc,0xdddddd,0xeeeeee)` no SKY_START e, quando o sky object e omitido na transicao de nevoa
  (`player_work[0]->pos.y > -FOG_CLOSING || player_work[0]->pos.y < -FOG_OPENED`, ou seja, fora da faixa
  [-FOG_OPENED, -FOG_CLOSING]; ~44-50 s da demo), o original/PC mostra o back color claro; o Zeebo mostrava preto.
- **Correcao (uncommitted, working tree)**: `zstrip_set_back_colors(c0,c1,c2)` guarda as 3 cores ARGB; `kmSetBackGroundPlane`
  em `zkamui.c` le `uBaseRGB.dwPacked` (offset 24 do KMVERTEX0) dos 3 vertices e chama o setter; `zscene_game_frame` usa
  `glClearColor` se as 3 cores sao iguais ou desenha um quad de tela cheia com gradiente (3 cantos + canto inferior direito
  = direita+baixo-esquerda-esquerda, saturado, como `Scene::back_plane` do PC), com depth/blend/textura/fog desligados e
  `gl_shadow_reset()` ao final. Vale para qualquer estagio que use `njSetBackColor` (stg01 beach act2 `0x444cff`, stg02 Windy
  modo branco `0xffffff`, stg04 highway, stg08 icecap, etc.), nao so a demo 3.
- **Validacao do fix**: build `make -C ports/zeebo` (7 s) + `game.mk mod` demo 3 (756/756 objetos, 58 s) com
  `TRACE=1 TRACE_DEMO=3 ZMAT=2 ZFMA=1 ZFLOATS=1 ZRZ=1 ZEXACT=2 AUDIO=1`; captura `zeebx-headless` GPU (155 s) e encode
  `_gpu`/`_sync_gpu`; comparacao ORIGINAL/PC/ZEEBO em 20,30,44,46,48,50,51,52,53 s: o fundo claro agora aparece no ZEEBO em
  44-50 s, sem pretos indevidos (restam diferencas sutis de tom/neve). Videos antigos da demo 3 preservados em
  `~/.hermes/cache/scratch/videos_tmp/old_zeebo_demo3/`; demos Zeebo 1,5,7,9,11 foram recapturadas com o fix (log em
  `~/.hermes/cache/scratch/videos_tmp/zb_gpu_bgfix_job.log`; backup dos antigos em `old_zeebo_bgfix_all/`).
- **Verificacao das demos 7, 9 e 11 no original JP (skip5)**: como a demo 5 original entra em loop, foi feita uma copia do GDI
  JP em `~/.hermes/cache/scratch/videos_tmp/orig_skip5/` com o primeiro sample de `K_KNUCK.BIN` trocado por `0xffffffff`
  (end marker; o GDI original nao foi tocado). Isso encerra a demo 5 no primeiro passo e o attract avanca: demo 7 (Amy/Shelter)
  em ~720-765 s da captura live, demo 9 (E-102/Windy) em ~882-920 s, demo 11 (Big/Beach) em ~993-1065 s. Captura em
  `SSD500/sa1-demo/videos/orig_jp/run_skip5/` (`capture_video.mp4` 640x480, 30 fps, 37330 quadros, 1244.333 s; `live_ref/`).
  Casamento de imagem 32x24 cinza contra `pc/demoN.mp4`:
  - demo 7: live 720->PC frame 40 ... live 766->PC frame 1341, MAD mediano 2,5 (min 1,1; max 9,8); Amy parada depois
    dos ~10 s e igual no original JP.
  - demo 9: live 882->PC frame 0 ... live 920->PC frame 1015, MAD mediano 9,6 (min 1,1; picos ate 22,8 em HUD/efeitos);
    progressao de quadros identica.
  - demo 11: live 993->PC frame 19 ... live 1064->PC frame 2132, MAD mediano 3,3 (min 1,3; max 14,3); a pescaria
    (linha 25->4 m, peixe ~20 s, Big andando depois) e igual no original JP.
  Com 1/3 (live_ref do run1), 5 (loop original) e 7/9/11 (run_skip5), **todas as 6 demos gravadas batem com o disco JP
  original**; nao ha regressao de logica do decomp/port. As diferencas visiveis apontadas (Tails na cerca, Knuckles caindo,
  Amy parada, Big "pulando") sao comportamento do proprio jogo original.
- **Zeebo com o fix, todos os videos**: as 6 demos foram recapturadas em GPU com o applet corrigido e reencodadas
  (`demoN_gpu.mp4`/`demoN_sync_gpu.mp4` no SSD; backups dos antigos em `scratch/videos_tmp/old_zeebo_demo3/` e
  `old_zeebo_bgfix_all/`); `_sync_gpu` mantem os mesmos 1290/1639/3600/1366/1019/2181 quadros do PC; os `_gpu` teem audio.
  A montagem `videos/side_by_side/demoN_3up.mp4` foi refeita com o Zeebo corrigido (backup antigo em `old_side_by_side_bgfix/`).
  Conferido visualmente em amostras de 1/3/5/7/9/11: sem tela preta/fundo cobrindo cena; demo 3 com o fundo claro em 44-50 s.
- **Gates executados** (working tree, sem commit): `make -C ports/zeebo` OK, `ports/zeebo/check.sh` OK (applet swaps=173,
  texturas=9; pad e timer OK), `make -C ports/zeebo host-selftest` PASSED, `novfp.sh build/zeebo/sa1g.elf` 0 VFP. O
  `hash_ref check`/`CHECK_GAME=1` e o rebuild de release normal nao foram rodados (build atual e TRACE demo11 + flags de
  investigacao; fullset intocado com `sa1n.mod` `4ecbf924...`). Evidencias em `SSD500/sa1-demo/videos/orig_jp/evidence/`.
- **Pendente neste bloco**: rodar `hash_ref check`/gates de release num build normal `AUDIO=1` com o fix e decidir com o Rafael
  se publica/instala; manter a limpeza pendente ate o OK dele (nada de `/mnt/200GB/dctmp_av`, `build/zeebo` ou logs foi
  apagado).
