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
