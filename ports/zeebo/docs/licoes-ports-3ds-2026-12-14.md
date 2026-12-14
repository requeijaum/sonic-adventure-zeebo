# Lições dos ports de Sonic Adventure para o New 3DS

Data: 14/12/2026. Só leitura: nada dos repositórios analisados foi copiado para este
projeto. O post do Reddit que originou a análise (`r/3dshomebrew/comments/1yflmrq`) **não
pôde ser lido** (feed .rss com 404; o Reddit bloqueia o acesso anônimo). Tudo abaixo vem dos
repositórios, clonados em `~/Downloads/`.

## 1. Fontes e profundidade de leitura

| Repositório | Commit | Leitura |
|---|---|---|
| `EthanB100/SARecomp3DS` (clone em `~/Downloads/SARecomp3DS`) | `6b71382` | **Docs** lidos: README, ARCHITECTURE, PERFORMANCE, ROADMAP, design/{hot-cold-split, link-order, register-saves, real-hardware, gpu-ab}. **Código**: só amostras por subagente (`linkorder.py`, `coldsplit.py` docstrings, `ninja_native.c:2680-2780`, `recomp.c`, `stephash.c:1-60`, `audio_limit.h`). |
| `falconnor4/sonic-adventure-3ds` (clone em `~/Downloads/sonic-adventure-3ds`) | `77eaf75` | **Docs** lidos: 3DS.md inteiro, ENGINE.md (parcial), mensagens de ~10 commits. **Código** lido por mim: `scene.cpp:205-262` e `1160-1205`, `ninja.cpp` (`ninja_scaled`), `3ds.mk`, `threads.c:1-60`, diff do commit `cb2e821` (culling). Amostras por subagente (não verificadas): `fast.c`, `scene.cpp` (`key_of`, `replay`), `backend.cpp` (partes), `front.c`. |

Subagentes fizeram poucas chamadas cada; **suas afirmações estão marcadas
[SUBAGENTE-NÃO-VERIFICADO]**. As demais estão marcadas [LIDO], [MEDIDO] (executei) ou
[HIPÓTESE].

Uma segunda leitura (seção 6.1) cobriu `backend.cpp` inteiro, `fast.c`/`math.c`, `front.c`,
`main.c`, `threads.c`, `loads.c`, `3ds.mk`, `idle_skip.c`, `fast/*`, `audio*`, `padlatch`,
`padsample`, as ferramentas de layout e os relatórios. Uma terceira leitura (seção 6.2) cobriu `client.cpp`, `sound.cpp`, `sound.c`, `movie.c`,
`gdfs.c`, `pvr_c3d.c`, `fps60.c`, `sceneskip*.c`, `warp*.c` e o trecho de clipping do
`ninja_native.c`. Resíduos (lista no fim da 6.2): `dsp.h`, `pvr_tex.c`, `texels.h`,
`sawarp.h`, `scene.c`, `ta.c` (implementação de `tsort`), `main.c` do EthanB100 e o início
do `ninja_native.c`.

## 2. Os dois projetos

### 2.1 EthanB100/SARecomp3DS: emulação + recompilação estática

[LIDO, docs] Não é port do decomp. Roda o binário SH-4 do disco **PAL europeu** no New 3DS:

- interpretador SH-4 de referência, com HLE de BIOS, GD-ROM, Maple, Holly, TMU e DMA;
- recompilador estático SH-4 → C em quatro camadas (v2 com registradores em locais, threaded
  com ~12 B por instrução contra 77-152 B no v2, tier de funções para loops, natives
  escritos à mão com hash do código que substituem);
- driver ARM7 original sobre AICA emulada; renderizador que captura as listas do
  PowerVR2 e redesenha com citro3d;
- "fast engine" que relaxa só o tempo (o relógio de dispositivo para enquanto o guest
  computa), mantendo a matemática exata, verificada por hash por passo lógico.

Desempenho declarado: ~22 fps em gameplay (30 = velocidade cheia); nas 6 fases mais lentas
~20 fps e velocidade cheia em 12% do tempo. Gargalo: CPU; o custo por instrução
(~3,5 ciclos) é dominado por miss de cache de instruções.

### 2.2 falconnor4/sonic-adventure-3ds: o decomp compilado para ARM11

[LIDO] Fork do `reshaped/sonic-adventure`, **o mesmo upstream do nosso port**:
`ports/zeebo/tools/upstream.base` = `004279f`, que é o último commit de Kyle Mayer no
histórico do fork; os 40 commits seguintes são de Jean Brown (21 a 27/11/2026) e
muitos têm `Co-Authored-By: Claude`, então as afirmações dos textos de commit devem ser
checadas, não aceitas.

- Compila o C do jogo com devkitARM (`-march=armv6k -mtune=mpcore -mfloat-abi=hard
  -mfpu=vfp -fsigned-char -ffp-contract=off -fno-toplevel-reorder -fno-strict-aliasing
  -fwrapv -frounding-math`, `3ds.mk`), com o motor (`engine/`) e um backend citro3d.
- RAM do jogo fixa em `0x0c000000`, porque os arquivos do disco guardam ponteiros para si
  mesmos (3DS.md). O nosso `zrebase.h` resolve um problema vizinho (endereços fixos do
  jogo mapeados numa arena `ZDC`, constantes de link para inicializadores estáticos), mas
  não é a mesma solução.
- Desempenho declarado: 30 fps nos menus; nas fases grandes o desenho excede um quadro e o
  jogo perde até um quarto da velocidade (3DS.md, "Not done yet").
- Lacunas declaradas: fog, offset colour, rumble, DSP cai quando o mixer não acompanha, e
  "play math may differ ... recorded demos may part from their recording".

Esta é a base mais comparável ao nosso port: mesma árvore de código, mesmo alvo de classe
ARM11, mesma época.

## 3. Verificações feitas neste relatório

### 3.1 O shift no lugar de `/255` [MEDIDO]
`ninja_scaled` (`engine/pc/ninja.cpp:32-34`) usa `(v + 1 + (v >> 8)) >> 8` em vez de
`v / 255`. Testei todo `v` de 0 a 65535: **só 65535 falha**. O maior produto possível é
255 × 255 = 65025, logo a equivalência vale para todo valor alcançável.

### 3.2 O cache de cantos tem tolerância visível [LIDO]
`close()` (`scene.cpp:222-237`) aceita termos de rotação até 1e-4, translação até **0,02
unidade** e luz até 1e-3. A mensagem do commit `263fa02` diz "within a float's rounding",
o que **subestima**: um modelo que se move menos de 0,02 por quadro reaproveita cantos
velhos. Reuso declarado: 50-90% dos pontos de modelos em Emerald Coast.

### 3.3 A ordenação do blend é equivalente à nossa [LIDO]
Eles ordenam uma chave `(z, posição)` por triângulo e inserem na ordem (`scene.cpp:
1170-1198`), em vez de mover structs de 130 B (commit `924a081`: o fim da cena caiu a 1/4
no Azahar). Nosso `emit_sorted_pass` (`zstrip.c:2048`) itera `t_strips[t_order[i]]`, ou
seja, **já ordena índices** (ordenação por mesclagem sobre `t_order[]`, `zstrip.c:2223-2265`); não
há ganho a importar.

### 3.4 Culling de face [LIDO + HIPÓTESE]
O fork liga `GPU_CULL_BACK_CCW` para materiais de face única (`scene.cpp:742`,
`backend.cpp`, commit `cb2e821`) e **não escreve profundidade em blends**; sem isso, uma
forma translúcida mostrava o interior através do exterior.

No nosso port: `zlive.c:12` declara "sem culling de face"; as únicas chamadas em
`zstrip.c` são `glDisable(GL_CULL_FACE)` (linhas 3410 e 3505); nenhum arquivo do port usa
`NJD_FLAG_DOUBLE_SIDE`, embora `sdk/ninja/njModel.c:5033` o trate; `kmSetCullingRegister` é
stub (`zkamui.c:66`). O parâmetro `cull` de `draw_basic` é recorte de frustum, não de face.
**[HIPÓTESE]** possível interior visível em translúcidos de face única; o cabeçalho pode
estar desatualizado. Falta comparação visual com o PC.

Detalhe que importa para implementar [LIDO]: o nosso próprio upstream já calcula o bit
`SA_MAT_CULL` em `engine/sa1/records.c:1402` (`ninja && !(drawn & NJD_FLAG_DOUBLE_SIDE)`) e
`1441`; ele só vale para modelos Ninja (condição `ninja &&`), não para todo desenho. O nosso
`zlive.c` não usa esse caminho de registros: lê `m->attrflags` direto em `material_flags()`
(`zlive.c:182-184`), onde `NJD_FLAG_DOUBLE_SIDE` está disponível. Qualquer tentativa tem de
reproduzir a mesma condição do upstream, e o sentido do enrolamento no GL ES precisa de
teste (o fork precisou de `GPU_CULL_BACK_CCW` após uma rotação própria do picture).

### 3.5 Sinal de `char` [MEDIDO]
O ARM de `arm-none-eabi-gcc` define `__CHAR_UNSIGNED__` [MEDIDO com `-dM -E`]. O `char` do
SHC tem sinal (o comentário do `3ds.mk` do fork diz "as SHC's and the PC's are"); que o GCC
para SH-4 também tenha sinal por padrão eu **não verifiquei**. O fork usa `-fsigned-char` explicitamente ("the game and the engine test a char's
sign", `3ds.mk`). O `game.mk`/`Makefile` do nosso port **não** têm a flag (grep em game.mk,
Makefile, tools/*.sh e `zcc.py`). Compilei cada `.c` com e sem ela, usando o comando do
`game.mk` extraído de `make -n -B` (`-S`, comparação do assembly). **Segunda execução
(14/12), sobre os 4.092 comandos de compilação reais do build**, com as cópias
`patched/`/`rebased/` e as flags próprias de cada arquivo:

- Resultado: 3.970 compilações idênticas e **122 com código diferente**. Os eventos
  compilam alguns fontes várias vezes (`events/shared/*` por evento), então os 122 são
  **41 arquivos distintos**.
- A primeira execução (só `.c` originais, 3.098 arquivos, 49 diferentes, 7 falhas) está
  superada por esta. As 7 falhas daquela vinham das cópias patched/rebased que ela não usava.
  Nesta, 5 comandos (`dc/sdk/ninja/njDraw*.c` e `njDebug.c`) falharam no meu parser por
  terem um `echo` no meio da linha; refiz à mão: `njDraw`, `njDrawLine2D`, `njDrawLine3D` e
  `njDrawPolygon2D` são idênticos e **`njDebug.c` difere** (incluído na contagem acima).
- Os 41 arquivos:
  - `src/` e cópias: `event/event.c`, `hud/boss_name.c`, `path/curve.c`, `save/mail.c`,
    `patched/src/draw/text.c`, `patched/src/save/card.c`, `patched/src/system/util.c`,
    `rebased/src/object/download.c`.
  - `modules/`: `adv0130/mole.c`, `advertise/{card,font,voice_save}.c`,
    `al_race/{race_rival,scoreboard}.c`, `b_chaos4/boss.c`, `b_chaos6/boss.c`,
    `stg00/mole.c`, `stg08/snow_slide.c`, `patched/modules/{al_main/card,stg08/snow_trail}.c`.
  - `events/shared/`: `path_editor.c`, `sdk/_fmtin.c`, `sdk/_stf.c`, `sdk/strchr.c`
    (compilados uma vez por evento: 84 das 122 compilações).
  - `sdk/`: `ninja/{dummy,njDebug,njLoadTexturePvmFile,njTexStride,njTexinner}.c`,
    `runtime/{_fmtout,_its,_xtostr,strcat,strlen,strncpy}.c`, `shinobi/vmsutil.c`.
  - **Código nosso e do motor**: `ports/zeebo/{zlive,zshim,zshinobi}.c`, `engine/native/names.c`
    e `gen/zdups.c`.
- Efeitos vistos no assembly: `ldrb` contra `ldrsb` e `bhi` contra `bgt` em `path/curve.c`
  (`char` comparado a constantes); `uxtb` no índice de `icecap_trail_create(char player)`;
  constantes 166/132 contra -90/-124 em `race_rival.c`; em `names.c` o laço de hash faz
  XOR com o `char` (um byte ≥ 0x80 muda o hash); em `zlive.c` um leitor de dígitos
  (`c - '0' < 10`), em que a lógica é a mesma nas duas variantes.
- O próprio upstream marca `NOLINT(bugprone-signed-char-misuse)` em `event.c` e `util.c`, e
  `util.c:514` documenta um `@hack` que depende de `MOV.B` com extensão de sinal.
- **Conclusão honesta**: 41 arquivos têm código diferente, mas **nenhum caso foi
  demonstrado como mudança de comportamento**. Os que olhei são texto (Shift-JIS), flags
  testadas por verdade (`static char` em `b_chaos6`, `snow_slide`), um leitor de dígitos e
  hash de nomes interno. Não rastreei os chamadores de `icecap_trail_create(char player)`
  nem o `race_rival.c`. **Não** reconstruí o port com `-fsigned-char` nem rodei os gates de
  hash: isso exige rebuild do `build/zeebo`, que o nosso `build.sh` trata como operação que
  pede aprovação, e fica como a verificação decisiva.

## 4. O que vale tomar como lição

### 4.1 Medição e método (prioridade alta)
- Reportar por categoria de cena (filme, cutscene, gameplay, menu, loading, save) a média
  de fps, o **1% low** e a **fração de quadros em velocidade cheia**, mantendo "work fps"
  separado de "fps visto" [LIDO, PERFORMANCE.md]. O nosso `fps_matrix.sh` mede só a
  emulação no zeebx (docs próprias) e o relatório O01 de 03/12 tinha a medição no aparelho
  pendente (não reli os relatórios posteriores).
- Classificar a cena lendo RAM do jogo: modo (`0x8C7608B0` no PAL deles), estado da fase,
  fase/ato, evento, demo tocando [LIDO, 3ds-performance.md]. Os **endereços são do binário
  PAL**; para o nosso JP decomp o equivalente são os símbolos do código-fonte.
- Comparar por campos, não por tempo de parede: a emulação é determinística, então duas
  builds se comparam pelo tempo para chegar ao mesmo campo [LIDO].
- A/B no aparelho (`gpu_ab`): alterna um knob por vez em janelas de 40 quadros na ordem
  A B B A B B A para cancelar deriva, e só aceita diferença maior que a deriva medida
  [LIDO, gpu-ab.md]. Aplicável aos nossos toggles de feature; lembrar que `zfeat_mode` ignora
  toggles durante `demo_playing` (`zlive.c:1670`, relatório de 03/12), então esses testes
  precisam de gameplay controlado.
- Estimativas por contagem de instruções valem ~3/4 do ganho real; ganhos de cache de
  instruções não aparecem em emulador [LIDO, PERFORMANCE.md].

### 4.2 Demos e determinismo (relacionado ao nosso O17)
- O fork declara que o play math pode divergir "onde o SH-4 funde multiplicação e soma, o
  que o VFPv2 não faz, então demos gravadas podem divergir" [LIDO]. É a mesma causa que o
  nosso `zrz.c`/`zfma` já tratou (6 demos idênticas ao PC com `ZRZ=1`, docs próprias).
- O ROADMAP do EthanB100 diz "Knuckles' attract demo dies five times in Red Mountain ...
  Not investigated" [LIDO]: mesmo sintoma em outra engine, sem causa conhecida.
- **Hash por passo lógico com máscara** (`stephash.c`): após cada passo hasheia o estado do
  jogo; dois motores devem dar a mesma sequência para as mesmas entradas. A máscara exclui
  estado de biblioteca, rascunho de desenho, som, buffers de disco/DMA e pilha morta, e
  **inclui** o `rand()` do SHC e as regiões constantes (pega escritas perdidas)
  [LIDO, step-hash.md]. Para o O17, localizaria o primeiro passo divergente em vez do desvio
  final. Ponto de hash deles: a espera entre passos lógicos.

### 4.3 CPU
- **Hot/cold split e ordem de link** [LIDO, docs; código só em amostra]: o GCC recusa
  `-freorder-blocks-and-partition` no ARM por causa de literal pools; eles separam o código
  frio por script sobre o assembly (`coldsplit.py`) e geram um arquivo de ordem a partir de
  perfil de blocos por categoria de cena (`linkorder.py`: `common` ≥30% dos campos, por
  categoria, `rare` <2%). Declaram ~30% menos páginas tocadas por campo. O ganho **só
  aparece no aparelho**. O nosso build usa `-ffunction-sections` (`game.mk:65`) e o
  relatório O15 trata hot/cold como hipótese. [LIDO] O link final usa o script gerado
  `zeebo_a.x` (`tools/gen_ovl.py`), com `*(.text .text.*)` e só `.text.AEEMod_Load` na
  frente; os programas passam por `tools/program.ld` com a mesma regra. **Não há ordem de
  link por perfil**: a ordem é a dos objetos. [SUBAGENTE-NÃO-VERIFICADO] alternativas mais baratas: `__attribute__((cold))`
  / `__builtin_expect` em caminhos raros, `-freorder-functions`, `--section-ordering-file`
  (GNU ld ≥ 2.43) ou script de linker.
- **Divisão no ARM11**: não há instrução de divisão; cada `/` inteiro vira chamada de
  biblioteca. O fork removeu três por ponto (3.1) e multiplica pelos recíprocos da tela em
  vez de dividir [LIDO]. Para nós a questão é outra (soft-float): as conversões de cor em
  `zlive.c:323-326` e `1619-1622` usam float e poderiam usar tabela ou inteiro. [HIPÓTESE]
  Sem medição.
- **Reuso de cantos entre quadros** (3.2): para o split-frame de 60 fps do nosso port. Se
  adotado, o limite de tolerância precisa ser decidido e medido por nós.
- **Natives com guarda de exatidão** (EthanB100) [SUBAGENTE-NÃO-VERIFICADO]: cada native
  guarda o FNV-1a do código que substitui e cai para o caminho de referência quando o hash
  não bate (overlays reusam endereços); toda mudança é verificada contra o interpretador
  por hash de passo. Não há oráculo equivalente no nosso port sem rodar uma referência no
  host.
- Descartado: `-fcall-used-r4..r10` sem prólogo, `native_switch` e o VFP RunFast são
  específicos do código gerado e do VFP deles.

### 4.4 Gráficos
- **GPU trava com valores inválidos no PICA200**: NaN, infinito ou valores acima de 2^24
  no shader (float24) travam o GPU; guardas descartam triângulos com UV NaN, UV ≥ 4096, e
  deslocam UV distantes por um número par de repetições, preservando também o wrap
  espelhado [LIDO, commits `97f6900` e `77eaf75`; código de `uv_sendable`
  SUBAGENTE-NÃO-VERIFICADO]. Quando trava, o watchdog grava `hang.bin` com o quadro
  incompleto e um leitor em Python aponta os triângulos mais distantes. O nosso `zlive.c`
  já conta e registra NaN (`fixf`, zlive.c:628-636), mas **não sei se o Adreno do Zeebo
  trava de verdade**; nenhum teste ou evidência nos docs.
- **Command buffer** com 12x o tamanho padrão e limite de 95%; batches acima disso são
  descartados e contados, porque `GPUCMD_Add` aborta o programa no estouro
  [SUBAGENTE-NÃO-VERIFICADO]. Desenho de degradação segura: perder geometria em vez de
  travar.
- **Texturas empacotadas no host** (ETC1 / ETC1A4 para lados ≥ 64, 16 bits para menores),
  com 1/4 dos bytes [LIDO, 3DS.md]. Mesmo desenho do nosso O13 (ATITC); confirma a direção.
- **Cache de textura invalidado por hash por página de VRAM** [LIDO, 3ds-performance.md].
  Só vale para nós se houver recargas redundantes; `ztexture.c` não foi lido nesta análise.
- **Disco**: o commit `81907a9` reduziu o load de Station Square de 14,5 s para 2,7 s no
  Azahar (a camada de disco varria a pasta SONICADV, ~280 ms por abertura; passou a ler
  cada pasta uma vez, ordenar e usar busca binária, mais um mapa do índice de texturas)
  [LIDO]. O nosso `try_open` (`zgdfs.c:41`) abre por nome, sem varredura visível, então
  provavelmente não temos o problema; não medi cargas no aparelho.

### 4.5 Pacing e política adaptativa
- **60 fps por quadro dividido**: a lógica fica a 30; cada quadro é desenhado em duas
  imagens se há folga. Concede 60 quando `busy + 2,5·draw < 0,85` de um frame, volta
  acima de 0,95, retém um estado por 30 quadros, tenta de novo após 300, e volta
  imediatamente se 3 de 30 quadros atrasam ou o som esvazia
  [SUBAGENTE-NÃO-VERIFICADO; constantes empíricas do ARM11 a 268 MHz, Emerald Coast].
  O que transfere é a estrutura com histerese, não os números. Serve de modelo para
  `res3d=auto` (`zstrip.c:185`) e para o O16.
- **Lag step** (EthanB100): quando o aparelho não aguenta, roda um terceiro passo lógico em
  um quadro atrasado, como um Dreamcast com lag [LIDO, lag-step.md]. Depende do gancho do
  TMU1 e de um endereço do binário PAL; não encontrei equivalente no nosso código (grep
  por TMU1/lag sem resultado), o que mostra só que não existe hoje.
- **Relógio**: reiniciar o relógio de vsync em vez de correr para recuperar quando o
  atraso passa de 6 vsyncs [SUBAGENTE-NÃO-VERIFICADO].

### 4.6 Som
- Mixer com orçamento por buffer: mede cada buffer e, acima de 90% do tempo de
  reprodução, desliga os efeitos DSP (≈4/5 do custo), mantendo vozes e música; tenta de
  novo após 10 s, com espera maior a cada falha [LIDO, 3DS.md]. O nosso áudio usa SFX
  pré-renderizados (`.zsf`), então o gargalo é outro; o padrão (orçamento com recuperação)
  é o que serve.
- Limitador suave inteiro com joelho a -3 dBFS e ganho padrão de 6 dB, sem estado
  [SUBAGENTE-NÃO-VERIFICADO, `audio_limit.h`].

### 4.7 Embalagem e robustez
- CIA nunca comprimido: o campo de tamanho comprimido tem 24 bits; uma imagem com mais de
  16 MiB faz o console rodar lixo [LIDO]. É uma falha silenciosa, parecida com as que o
  nosso `verify_install.py` já cobre para o eNAND.
- Escrever o pacote com outro nome e mover inteiro com `sha256` ao lado, para que uma
  cópia feita durante o build nunca pegue meio arquivo [LIDO, `263fa02`]. O nosso
  README diz que os `.ztx` e paks do **build** já são gravados por troca de arquivo
  (`.tmp` + `os.replace`); não verifiquei se o pacote final (`pack_enand.py`) faz o mesmo.

### 4.8 Vídeo
- O fork reencoda ao meio os filmes "altos" do CIA porque o 3DS não decodificava a tempo
  (commit `875217b`); o EthanB100 decodifica filmes com `pl_mpeg` adaptado (`movie_native.c`)
  [LIDO nos docs]. O nosso port também usa `pl_mpeg`; o roadmap registra o FMV em 59,6
  VSyncs / 30 fps com Work 5,1 ms (roadmap-ate-o-titulo.md:3175, zeebx), então não há
  lacuna conhecida aqui.

## 5. O que não se aplica

- Todo o lado de emulação do EthanB100 (interpretador, recompilador, AICA, ARM7).
- VFP RunFast, FIPR/FTRV via VFP e `SA_NUMERIC_NATIVE`: o Zeebo não tem VFP. O caminho
  inteiro exato do `fast.c` [SUBAGENTE-NÃO-VERIFICADO] seria o ponto de partida, mas o
  nosso `zrz.c` já cobre a exatidão.
- Estéreo 3D, tela inferior, exheader/CIA, Azahar.
- Threads e núcleos: a afirmação "o Zeebo é single-core" **não foi verificada** neste
  trabalho; qualquer ideia de mover trabalho para outro núcleo fica descartada até alguém
  checar.

## 5.1 Licenças (regra: estudar, nunca copiar)

[LIDO] `EthanB100/SARecomp3DS` é **GPL-2.0-or-later**; o `CONTRIBUTING.md` deles só aceita
código de outro projeto se a licença permitir. `falconnor4/sonic-adventure-3ds` herda o
modelo do upstream: Makefile, `dc.mk`, `config/*.mk` e os arquivos de `engine/`, `tools/` e
`tests/` são MIT (exceto onde há aviso próprio); **"the rest of the repository has no
license"**, o que inclui o código do jogo decompilado. Para este relatório só foram lidas
ideias e números; nenhum código foi copiado, e qualquer implementação nossa deve partir
da descrição, não do texto deles.

## 6. Oportunidades para o Zeebo, em ordem sugerida

| # | Oportunidade | Evidência | Custo | Estado |
|---|---|---|---|---|
| 1 | Testar `-fsigned-char` com os gates de hash e as demos | 3.5: 41 arquivos distintos mudam de código, nenhum efeito demonstrado | baixo: um rebuild (pede aprovação) + gates | **a fazer** |
| 2 | Comparar translúcidos de face única com o PC; se confirmar, ligar culling por `NJD_FLAG_DOUBLE_SIDE` (só modelos Ninja, como em `records.c:1402`) e desligar escrita de profundidade em blends; validar o sentido do enrolamento | 3.4 | baixo-médio | hipótese |
| 3 | Mapa de cenas por leitura de RAM e relatórios com 1% low e % de quadros em velocidade cheia em `fps_matrix.sh` | 4.1 | médio | fecha parte do O01 |
| 4 | Hash por passo lógico com máscara, para achar o primeiro passo divergente das demos | 4.2 | médio-alto | apoia o O17 |
| 5 | Ordem de link por perfil + `__attribute__((cold))` nos caminhos raros; medir **no aparelho** | 4.3 | médio | hipótese (O15) |
| 6 | Auditar conversões de cor em soft-float (`zlive.c:323-326`, `1619-1622`) com o `PROF=1` | 4.3 | baixo | hipótese |
| 7 | Reuso de vértices entre os dois quadros do split de 60 fps, com tolerância própria | 4.3, 3.2 | alto | só se o perfil apontar o transform |
| 8 | Política adaptativa com histerese para `res3d=auto` | 4.5 | médio | extensão do O16 |
| 9 | Teste de NaN/Inf e UV extremo nos vértices no Adreno do aparelho | 4.4 | médio, exige aparelho | desconhecido |
| 10 | Se um dia for preciso validar FIPR/FTRV/FSCA do `zfpu.c`: modelo independente do multiplicador de Booth do SH-4 em inteiros de 32 bits (`fast.c:251-414`) como oráculo de teste, sem copiar código | 6.1 | médio | só se surgir divergência |
| 11 | Se o hot/cold for tentado: gate pós-link equivalente ao `coldsplit_check`, mais perfil real por categoria; começar por `__attribute__((cold))` nos erros/raros | 4.3, 6.1 | médio | hipótese (O15) |
| 12 | Adotar as definições exatas do `benchreport` ("1% low" = média dos 1% piores quadros de jogo, quadro de jogo = 2 campos, `full%` por orçamento de ~33,4 ms) em `fps_matrix.sh` | 6.1 | baixo | comparável entre builds |
| 13 | Revisar o nosso gravador de saves (VMU/SD) contra a janela "remove antes do rename" encontrada no fork | 6.1 | baixo | não verificado no nosso lado |
| 14 | Verificar se o nosso `zhid.c` perde toques curtos a 19-28 fps; se perder, um latch de ≥ 2 campos por tecla como o deles | 6.1 | baixo-médio | hipótese |

## 6.1 Segunda leitura de código (14/12)

Método: 10 subagentes leram trechos definidos por arquivo; eu reli os pontos marcados
[LIDO POR MIM]. O restante vem dos relatórios deles, com linhas citadas, e fica como
[SUBAGENTE]. Cada um declarou o que **não** leu (listado no fim desta seção).

### falconnor4 (decomp em ARM11)

**backend.cpp** (lido por faixa: 1-720, 720-1480, 1480-2155):
- Guarda de GPU `sendable()`: aceita só valores finitos com expoente < 2^24; NaN e Inf
  falham [LIDO POR MIM, `backend.cpp:435-451`]. O comentário afirma que dois valores de 2^40
  passariam do limite do float24 do shader (2^50 de produto) e cita NaNs gerados pelo jogo
  no interruptor de Casinopolis. A alegação "para o GPU para sempre" é do autor, não
  verificada.
- `uv_sendable` (UV_FAR 256, UV_SPAN 4096, desloca por `2·floor(lo/2)`), `guard()` que
  colapsa o triângulo inválido num ponto seguro e contadores `unsent_*` (`:453-513`)
  [SUBAGENTE]. Risco notado: o deslocamento também reescreve UV de texturas CLAMP.
- `world_place()` monta as linhas do shader em double e troca determinante zero por 1.0
  (`:566-568`) [SUBAGENTE]: uma view singular inverte errado em silêncio.
- `place()` multiplica por 1/320 e 1/240 em vez de dividir (`:520-521`) [SUBAGENTE].
- `draw_batches` guarda o estado por chaves (combiner, blend, depth, cull, textura) e só
  reenvia o que muda, com contadores por tipo (`:731-775`); blends nunca escrevem
  profundidade (`:752-762`) [SUBAGENTE + diff de `cb2e821` lido por mim].
- Command buffer: 12× o padrão, limite 0,95, batches acima são descartados e contados
  (`:664-672`, aplicado em `:769-772`) [SUBAGENTE].
- Texturas: GPU pré-tileada com lados 8..1024; liberação adiada (`dying_textures`) até
  depois de `C3D_FrameBegin` (`:845-849`); tabela de escrita local `columns[1024]` estática
  e **não reentrante** (`:313`) [SUBAGENTE]. Tabelas de shades e luzes evictam o mais
  antigo em silêncio quando cheias (`:1779-1803`).
- **Orçamento do mixer** está aqui, não em `sound.cpp`: `EFFECTS_FULL 0,9`, média de ~8
  buffers, `EFFECTS_RETRY 10 s`, `EFFECTS_LONGEST 600 s`, espera ×6 se a tentativa falha
  logo [LIDO POR MIM, `:1380-1405`]. O mixer foi movido para o núcleo do sistema porque na
  mesma core do desenho levava o desenho a ~1 quadro por segundo e o load de Station Square
  nunca terminava (`:1501-1506`) [SUBAGENTE].
- `sixty()`: `ENTER 0,85`, `LEAVE 0,95`, `COST 2,5`, `LATE 1,05`, `LATE_MOST 3`, `HOLD 30`,
  `RETRY 300`, `WARM 8`; quadros com ≥ 4 quadros de duração (loads) são ignorados; queda de
  `audio_underruns` força voltar a 30 (`:1989-2068`) [SUBAGENTE, constantes conferem com a
  primeira leitura].
- **Bug no gravador de saves**: o comentário diz que uma escrita interrompida "leaves the
  save as it was" (`:1135`), mas o código remove o save antigo antes do `rename` do
  arquivo novo (`:1207-1211`) [LIDO POR MIM]; há uma janela em que um corte de energia deixa
  o save sem nenhum arquivo. É o tipo de falha que o nosso caminho de VMU/SD também deve
  evitar; não verifiquei o nosso.
- `sa_3ds_close` apaga texturas sem esperar a GPU (`:2135-2155`) [SUBAGENTE].

**front.c / main.c / threads.c / loads.c / 3ds.mk** [SUBAGENTE]:
- RAM do jogo em `0x0c000000` por `svcControlMemory`, heap mantido em 48 MB
  (`main.c:554-600`); o tratador de falhas cobre só a thread principal e não imprime
  símbolo do pc nem backtrace (`:340-377`).
- Watchdog em outra core: se `native_vsyncs` não muda por 3 s, registra as fases e grava
  `hang.bin` (`front.c:285-343`).
- Pacing: `VSYNC_TICKS` truncado; se a diferença passa de 6 vsyncs, o relógio é
  reiniciado; abaixo disso persegue sem dormir, o que permite até 5 quadros de rajada
  (`:251-278`).
- Pad: guarda `held_last` próprio para que o menu de pausa, que limpa os botões do jogo, não
  gere pressionamento duplo de START (`:345-371`).
- Threads do jogo: troca de contexto em ARM (`native_switch`, salva r3-r11, lr e d8-d15,
  não salva FPSCR), 64 KB por thread, 64 contextos, busca linear de 64 slots por troca
  (`threads.c`). Pilha do jogo de 1 MB sem página de guarda.
- `loads.c`: um arquivo de dados de programa ausente ou curto só é registrado em log; a
  região de overlay fica com dados do programa anterior e o jogo continua.
- `3ds.mk`: as regras dos objetos não listam `rambase.py`, `floats.py` nem o próprio
  `3ds.mk` como pré-requisitos, então editar ferramenta ou flags não recompila (`:165,174`);
  os flags de C++ não têm `-ffp-contract=off`, `-frounding-math` nem `-fno-strict-aliasing`
  (`:209`), enquanto os de C têm. O link usa `--no-check-sections`. A mesma classe de
  falha já nos mordeu: o nosso `build.sh` guarda um arquivo `.flags` justamente porque o
  `make` não rastreia flags passadas por ambiente.

**numeric/fast.c e math.c** [SUBAGENTE, lidos por inteiro; `sh4_fpu_approx.h`,
`sine.h` e `sine-console.h` não lidos]:
- Duas builds: a padrão e a "console" (`SA_NUMERIC_CONSOLE`, FPSCR H'40001, trunca para
  zero, denormais viram zero). As operações básicas são inteiras, truncam para zero, limitam o
  overflow a `0x7f7fffff` e descartam denormais. O `fdiv` usa divisão de 64 bits
  (`math.c:292`), cara no ARM11 sem divisor.
- FMAC fundido com um arredondamento só (`math.c:417-465`; caminho rápido em
  `fast.c:197-211` só para operandos normais).
- FIPR/FTRV padrão: soma exata em ordem, com prova de limite que aceita o resultado rápido
  só se os bits abaixo da mantissa ficam a ≥ 2^12 da borda (`fast.c:491-677`). FIPR/FTRV da
  build console modelam o multiplicador de Booth do SH-4 em inteiros de 32 bits
  (`fast.c:251-414`): é o candidato a referência se um dia precisarmos validar a nossa
  emulação de FIPR/FTRV (`zfpu.c`) contra um modelo independente.
- `SA_NUMERIC_NATIVE` (`fast.c:37-60`) troca FIPR/FTRV por expressões nativas do compilador:
  arredonda ao mais próximo, não segue a ordem do SH-4 e **não é exata**; o comentário
  admite diferenças em casos de borda de arredondamento. No Zeebo seria soft-float lento e
  sem truncamento para zero, então não serve.
- FSCA em tabela de meia volta de 32768 entradas (128 KB; `fast.c:62-63,716-723`); em
  FSQRT/FSRRA o `sqrtf` é só um palpite inicial corrigido por inteiros (`:213-249,681-707`),
  e em soft-float o palpite seria lento.

**Cliente, disco, vídeo e som** [SUBAGENTE; leitura parcial, o próprio subagente avisa]:
- Texturas: janela de 512 KiB sobre `textures.gpu`, entradas em ordem de índice (acessos
  aleatórios perdem a janela e leem 512 KiB), cópia extra do vetor, e o `resize` zera a
  janela a cada miss (`client.cpp:881-905`). Magic e contagem são a única checagem do
  pacote (`:920-922`).
- Pack: `ETC1_SIDE 64`; reamostra para potência de 2 por vizinho mais próximo; o build
  retorna 0 mesmo com texturas que falharam (`pack.cpp:29-94,205-207`), então pode sair um
  pacote parcial.
- Disco: cache de nomes por pasta com `qsort`/`bsearch` por `strcasecmp`, nunca invalidado
  (`gdfs.c:68-146`).
- Filmes: SFD dividido em M1V (vídeo) e MVA (ADX) na hora do build; no 3DS o ADX é tocado
  como música em stream; o relógio mestre é o áudio. **Não há descarte de quadros**:
  `movie_picture` decodifica todas as figuras atrasadas num laço (`movie.c ~289-350`), então
  um decodificador lento trava em vez de pular quadros.
- O stream de ADX lê SD de forma síncrona dentro da função de mixagem (`sound.cpp:380-399`).

### EthanB100 (SH-4 recompilado)

**natives** [SUBAGENTE, cabeçalhos e amostras; corpos do clipper e do tree walker só por
nomes]:
- Exatidão por construção: hash FNV-1a do código substituído (constantes como `TR_HASH`
  `0xDE2452A0`), segmentos de contagem fixa de instruções SH-4 com `FITS/NOFIT`, saída
  exata no início do segmento se não cabe no slice, e autotestes que reexecutam blocos no
  interpretador (`ninja_native.c`, `native_common.h:36-90`, `game_native2.c:2359-2371`).
- O `matrix_native` cobre ~8% de todas as instruções SH-4 (`matrix_native.c:3-7`):
  chamadas de 5 a 45 instruções vindas do percorredor de árvore de objetos.
- Iluminação: `fipr → *127,5+127,5 → ftrc → clamp 0..255`; o clamp usa um `vcvt` + clamp
  inteiro e prova por varredura de todos os 2^32 padrões de float (`ltclamp_check.c`). **Exige
  VFP**, então não se aplica a nós.
- Ideias de algoritmo aplicáveis em C: índice hash para as buscas de colisão (`cwindex`,
  `CW_MAX 1024`, hash multiplicativo, primeira posição ganha), descompressão PRS com cópia
  em blocos e atalho `memcpy` quando distância ≥ comprimento, e transformação com uma
  divisão `1/z` por ponto. Em C nosso o que existe é a decomp original; o ganho possível
  é por menos chamadas, não por trocar a semântica.
- O subagente nota que os natives replicam quirks do SH-4 (por exemplo, ponto ímpar
  escreve e conta um ponto a mais), então "limpar" um resultado muda o jogo.

**fast engine / hash / lag step / idle skip / warp** [SUBAGENTE; leu `idle_skip.c`,
`fast_sync.*`, `lagstep.c`, `stephash.c`, `irqsync.c` e os docs por inteiro; os arquivos
`fps60.c`, `sceneskip*.c`, `warp*.c` e `fast.c` **não** foram lidos, então fps60/scene-skip/
warp vêm só dos docs]:
- `stephash.c`: 66 regiões cobrindo `0x8C000000-0x8D000000`; as marcadas `MASK_IN` entram
  no hash combinado, as `MASK_OUT` são hasheadas e registradas por região mas não
  reprovam. Heap hasheado "alocador-ciente" (blocos livres e pilha morta zerados). Cada
  linha `E` traz também modo de jogo, contador de passos e botões. `SA_STEPLOCK` alimenta
  cada leitura do controle com o pad de referência do ponto E seguinte, para um segundo
  motor ver a mesma entrada por passo.
- Limites: só roda no host (unidade vazia no 3DS); filmes e loads bloqueantes não têm
  pontos E; a máscara vem de um censo de **escritas**, não de leituras, então uma região
  marcada OUT por engano esconde divergência real.
- Lag step: uma escrita de registrador (`r4 = -1`) no ponto E, protegida por hash do
  código (`K_CODE_FNV 0xC392860C`) e por 6 condições de contexto; política com médias
  móveis, persistência e permanência mínima que dobra ao oscilar. O doc admite que o efeito
  não está confirmado em console.
- Idle skip: só um alvo, o servidor do filme CRI (`0x8CECF91C`); prova de periodicidade por
  verificação com interpretador observador; refaz o estado exato ao chegar interrupção.
  Está **desligado no fast runtime**.
- Warp machine: tudo por `sa_write` (que chama `idle_skip_reset`), toda escrita registrada
  como linha `poke:`, repetição aplica os pokes com checagem do valor antigo. Mudar de
  personagem dirige o jogo pelo título. É uma ferramenta de teste para alcançar qualquer
  fase; no Zeebo precisaria de um equivalente fora do host.

**plataforma** [SUBAGENTE; `pvr_c3d.c` só 320-445, `main.c` só 2405-2450 e `ta.c` só
cabeçalhos]:
- `tsort` fica em `core/video/ta.c`, não em `pvr_c3d.c`: chave por triângulo = soma de 1/w
  limitada à faixa visível, radix sort LSD; refinamento em grade de 1.200 amostras com
  tolerância de 2%, ordenação topológica com Tarjan para ciclos; 22 de 37.521 refinamentos
  desistem e usam só a chave. O modo 2 reduz 63% do erro de pixel contra o modo 0 em 340
  quadros, mas piora 20 deles. O comentário de `tlocal` está desatualizado: o padrão no
  código é 2 (`hwsys.c:366`).
- Guarda de NaN do vértice: `z` preso em `[1e-6, 1e6]`, `x/y` em ±1e6, NaN em x ou y manda o
  triângulo para além do plano distante (`pvr_c3d.c:362-388`).
- Controle de fila de áudio: alvo de 90 ms, máximo de 160 ms, controlador PI com
  ±1% de variação de taxa, "estol" único baixa a referência em vez da taxa, estol repetido
  em 12 s sobe o alvo ×1,5 (`audio_ctl.c:27-461`).
- Latch de pad: cada pressionar e soltar fica ≥ 2 campos; um piscar de uma amostra que
  termina dentro do campo é descartado; se o histórico enche, descarta as amostras **mais
  novas** (`padlatch.h`, `padsample.c:177`).
- Limitador de áudio inteiro, joelho C2 em -3 dBFS, ganho padrão 6 dB (`audio_limit.h`).
- Limitador de quadros: atraso limitado a 4 campos (cap, não reset), nunca dorme atrasado
  (`main.c:2419-2450`).

**ferramentas** [SUBAGENTE, lidas por inteiro]:
- `coldsplit.py`: só funciona em GCC com `-S -dA` e `-ffunction-sections`. Move para
  `.coldtext.F` o bloco cuja contagem estática < `freq × entrada` **ou** cujas arestas de
  entrada são todas improváveis/vindas de blocos frios (ponto fixo maior). Nunca move o
  bloco de entrada, alvos de `switch`, blocos com `adr`/`[pc`, nem funções com `.cfi`,
  dados em código ou referência de pool desconhecida. Copia as palavras de pool usadas por
  blocos movidos (alcance `LDR_REACH 3000` bytes) e insere `b` quando muda o fall-through.
  **Discrepância**: o docstring diz padrão `--freq 0,005`, mas o código inicializa `0.0`
  (`coldsplit.py:11` contra `:55`) [LIDO POR MIM]; o doc `hot-cold-split.md` também cita
  0,005, então o valor efetivo vem do Makefile deles, que eu não conferi.
- O autor mede que, para código escrito à mão, as contagens estáticas do GCC são ruins
  (60-97% das instruções movidas estariam em blocos que rodam em mais de 5% das chamadas), e
  por isso há `--edge-freq` e `handorder.py` (perfil `llvm-cov`).
- `coldsplit_check.py`: verificador pós-link que compara os dois ELFs função a função
  (mesmas instruções exceto offsets de branch/literal, mesmos alvos de chamada, mesmos
  literais, mesmas entradas de `switch`). É genérico para ARM/GCC e é a rede de segurança
  a replicar se um dia fizermos hot/cold.
- `linkorder.py`: banda `common` se a probabilidade de toque ponderada ≥ 0,3 (por ser ~metade
  dos campos a 30 fps), `rare` se < 0,02, e o resto por categoria; saída em script de linker
  com as partes frias de todas as funções ordenadas logo depois do bloco quente, para o `ld`
  não colocar uma metade fora do alcance de ±32 MiB.
- `benchreport.py`: o "1% low" é a **média de fps dos k quadros mais lentos**
  (k = ⌈n·0,01⌉), não um percentil; um quadro de jogo são dois campos consecutivos;
  `full%` conta quadros de jogo com trabalho ≤ ~33,4 ms (por dois campos); `game fps` =
  min(30, fps emulado / 2). `whereprof.py` amostra a thread de emulação a cada 1 ms
  classificando por tipo de código e lê contadores PMU do ARM11 (CPI, miss de I-cache,
  stalls) por categoria de cena.

### O que cada subagente declarou não ter lido
- `backend.cpp`: lido por faixas (1-720, 720-1480, 1480-2155), mas `texels.h` (o tiling) e
  o corpo de `audio_main`/`audio_ready` não aparecem nas faixas; o subagente da primeira
  faixa não confirmou o formato do tiling.
- `numeric`: `sh4_fpu_approx.h`, `sine.h`, `sine-console.h`.
- Cliente/som: `client.h`, maior parte de `client.cpp`, `sound.cpp` e `sound.c`, `gdfs.c`
  além de ~200 de 622 linhas, `movie.c` além de quatro faixas.
- EthanB100: corpos do clipper, `tx_fused*`, `idle_check` de `sh4_ops.h`, `fps60.c`,
  `sceneskip*.c`, `warp*.c`, `fast.c`; `pvr_c3d.c` e `main.c` quase inteiros (5.256 e 3.148
  linhas); implementação de `gs_refine`.

Duas afirmações dos subagentes que **não** passaram: a primeira leitura disse que o
shift-por-`/255` não estava nos arquivos lidos (estava em `engine/pc/ninja.cpp`, verificado
em 3.1), e a que citava "2^40" como limite do float24 (é o valor rejeitado no comentário
de `sendable()`; o limite aplicado é 2^24).

## 6.2 Terceira leitura: arquivos que faltavam (14/12)

Cobre o que a 6.1 listava como não lido. Cada leitor declarou as faixas lidas; as faixas
foram: `client.cpp` 1-1008 e `client.h` 1-193; `sound.cpp` 1-1671 e `sound.h` 1-280;
`sound.c` 1-803; `movie.c` 1-638; `gdfs.c` 1-622 (falconnor4); `fps60.c` 1-540 e `fps60.h`;
`pvr_c3d.c` 1-5256; `warp.c` 1-1839, `warp_doors.c`, `warp_targets.c`, `warp_upgrades.c`,
`warp.h`; `sceneskip.c`, `sceneskip_table.c`, `sceneskip.h`; `ninja_native.c` 1739-2773
(EthanB100). Eu reli por conta própria os pontos marcados [LIDO POR MIM].

### falconnor4: cliente SA1 (`client.cpp`)
- **Arquitetura** [SUBAGENTE]: o cliente não intercepta chamadas do jogo; ele reproduz um
  fluxo de registros de captura (`SA_CAP_*`, `SA_REC_*`) e despacha cada um (`record`,
  `:523-834`). Registros mais longos que o mínimo conhecido são aceitos (tabela de tamanhos
  mínimos, `:537-559`), então o formato é compatível para a frente. Não há som, storage
  nem filme neste arquivo.
- **Vazamento de contabilidade no 3DS** [LIDO POR MIM, `client.cpp:36-48,123-144`]: ao criar
  um recurso `held += desc.bytes`; para texturas no 3DS os bytes são liberados na hora
  (`bytes = std::vector<uint8_t>()`), e na aposentadoria `held -= found->second.size()`, que
  é 0. Resultado: `held` e `held_most` só crescem para texturas. É só contabilidade (relatório),
  não vazamento de memória.
- **Cache de malhas** [SUBAGENTE]: criação preguiçosa na primeira vez que a malha é
  desenhada; falha é lembrada (`tried`) e nunca repetida; malhas sem uso por 30 quadros são
  liberadas, checando a cada 16 (`MESH_KEEP 30`, `AGE_EVERY 16`, `:104-120`), mas os bytes
  de origem nunca são descartados. Subtração sem sinal de contador de quadro: se o contador
  reiniciar, todas as malhas seriam liberadas.
- **Textura do pack** [SUBAGENTE, `:875-939`]: `romfs:/textures.gpu` = magic + contagem +
  tabela `{offset, bytes}` + blobs; janela de leitura de 512 KB que só anda para frente na
  prática (acesso anterior à janela relê 512 KB); o `resize` zera a janela a cada miss;
  validação só por magic e contagem igual à do índice (um índice velho com a mesma contagem
  passaria). Se `packed_texture` falha, cai em silêncio para a decodificação em CPU (lenta).
- **Palette**: uma só versão por vez; registro curto não zera o resto, então sobram dados
  do anterior [SUBAGENTE, `:636-650`].
- **Lista de materiais**: textura nula fica guardada na lista de materiais até evicção; uma
  textura que carrega depois não é recuperada [SUBAGENTE, `:226-260`].
- O harness `try_stale` (`:295-355`) emite desenhos em handles mortos para provar que o
  runtime os recusa. Não faz parte de um port final.
- Transferível: LRU por quadro para limitar RAM de malhas; carregar pacote pré-convertido
  com janela sequencial; liberar bytes de textura logo após o upload.

### falconnor4: som (`sound.cpp`, `sound.h`, `sound.c`)
- **O mixer é um AICA/AICA-driver inteiro em CPU** [SUBAGENTE]: 64 vozes, 8 portas, 16
  canais, 128 bancos, 2 streams; memória de som 2 MiB; no 3DS, buffer de comandos 3 MiB e
  janela de stream de 32 KiB (`sound.h:21-57`). Estado de voz quase todo em **double**.
- **Custo no Zeebo (sem VFP)**: tabelas em double (`ATTACK_MS`, `DECAY_MS`, `LFO_HZ`);
  ganhos por `pow()` (cerca de 6 `pow/log2` por evento de voz, `tune()`/`gains()`,
  `:799-858`), LFO com `exp2f/expf` a cada amostra de voz modulada (`:1080-1120`), filtro de
  dois polos em double com clamp em ±1 (`:1127-1158`), e `position += step` em double por
  amostra. O que é **inteiro** e portável: decodificação ADX (`:1316-1356`), ADPCM de voz,
  leitura PCM, análise do banco SMPB, sequenciador e o anel do DSP (o corpo de `dsp.h` não
  foi lido). O subagente estima 30-60 operações double por amostra de voz com filtro e LFO;
  isso é **estimativa dele, não medida**.
- Pontos de risco confirmados na leitura: `effects_bypassed_` é bool não atômico; o
  bypass **congela** o DSP em vez de limpá-lo (efeito residual ao religar é inferência);
  `sequence_event` descarta notas acima de 32 seguradas; `take_voice` pode roubar voz ainda
  segurada; `qsound_place` só funciona com uma versão específica do driver (`memcmp` em
  `+0x20`); o stream de ADX lê SD de forma síncrona dentro do callback de mixagem
  (`:380-399`).
- **`sound.c` (adaptador Shinobi/CRI)** [SUBAGENTE]: relógio de áudio derivado de vsyncs
  (`VSYNC_NS 16683350`), o que torna o jogo determinístico com ou sem som (`:1-9`);
  `READ_AHEAD_MS 136` modela o atraso inicial do Sofdec; `ADXT_Create` escolhe o stream 0 se
  `maxnch >= 2` (música) senão 1 [LIDO POR MIM, `:562-577`]; a afirmação de que o filme usa
  `Create(2)` e portanto divide o stream 0 com a música vem do subagente e **não verifiquei**.
  No caminho de arquivo do 3DS o relógio começa em `native_vsyncs` ignorando `wait_ms`, o
  que desalinha ~8 vsyncs o relógio do jogo e o som audível (inferência do subagente).
  Sem verificação de overflow em `adx_size` (um cabeçalho hostil estouraria no ARM de 32
  bits) nem de limites em `sdMultiUnitDownload`.

### falconnor4: filmes (`movie.c`) [SUBAGENTE]
- Sincronismo: 2 vsyncs por quadro de filme (30 fps); o áudio nasce no quadro 14
  (`START_FRAMES 14`); o brilho aparece 2 quadros depois (`SHOWN_FRAMES 2`); o número da
  figura é `round(tempo × taxa)`, onde o tempo vem das amostras ADX; o filme termina quando
  `ADXT_GetStat != PLAYING`. Verifiquei `START_FRAMES` e `SHOWN_FRAMES` no código
  [LIDO POR MIM, `movie.c:77-81`].
- **Sem descarte de quadros** (`movie_picture`, `:290-355`): decodifica todas as figuras
  atrasadas num laço, então o custo vira rajada de CPU. A conversão YUV420 → YUV422 é feita
  em C por pixel, com `realloc` a cada quadro sem checagem de NULL, e não trata largura
  ímpar. Antes do quadro 14 o tempo de áudio é 0, então o fade de entrada só começa depois.
- No Zeebo (GL ES) a textura YUV422 não existe nativamente: converter em RGB565/RGBA, ou
  melhor, subir 3 planos e converter por fragmento; o caminho `movie_open` de SFD inteiro na
  RAM não serve (precisa do formato M1V/MVA pré-dividido).

### falconnor4: disco (`gdfs.c`) [SUBAGENTE]
- Lê cada pasta uma vez, ordena com `qsort`+`strcasecmp` e acha com `bsearch`; cache de
  pastas nunca invalidado; falha de `realloc` trunca a lista em silêncio e a pasta
  truncada fica no cache; `in_code` usa símbolos do linker (`__executable_start`, `etext`)
  que podem não existir no ARM do Zeebo; SHA-256 manual só usado por
  `native_disc_differs` para conferir o disco contra a tabela compilada.

### EthanB100: `fps60.c` [SUBAGENTE]
- Mecanismo: gameplay roda `SetFrameRate(P=2, N=2)` (lógica a 60, desenho só no passo 0).
  O código reescreve P e N para 1,1 em fronteiras de quadro e uma palavra de paridade em
  `0x8C754E0C` vira a cada vsync. Recusa-se a ligar com `video != 60` ou se o FNV-1a de 4
  faixas de código divergir da PAL v1.003.
- **Lista de estado "uma vez por quadro"** (~20 sítios com hash de código): o código
  desenha/atualiza dentro do portão `i != 0`, e com 60 fps esse estado rodaria duas vezes
  mais rápido; os sítios corrigidos trocam o portão por paridade (`mov.l @rX → @(4,rX)`),
  halvam um passo de ângulo (`0x400 → 0x200`) ou trocam `tst` por `clrt`. Cobertos:
  objetos giratórios de Station Square e Chao, pulso de personagem, pulso do HUD de anéis,
  barra e cabeças de corrida da Tails, temporizadores em Emerald Coast, Speed Highway, Lost
  World e Casinopolis, peça giratória de Windy Valley, efeitos da Amy, cadeia do jogador e
  um fade. **Não cobertos**: Red Mountain, Ice Cap, Twinkle Park, Hot Shelter e qualquer
  outro portão não enumerado. Não há tabela do que falta.
- Política adaptativa (do lado da plataforma): prevê o custo a 60 como 0,5·(desenhado +
  não desenhado) × razão por cena (padrão 1,45, mínimo 1,2); sobe se a previsão ≤ 0,93 de
  campo; cai por atraso ou por custo; a espera por cena começa em 120 campos e dobra até
  1800 após falha rápida.
- **Lição para o nosso `fps=60` (split-frame)**: a lista de sítios é uma lista de auditoria
  do estado atualizado uma vez por quadro. No nosso port, que tem o código-fonte, o
  equivalente é procurar portões `i != 0`/paridade no fonte do decomp e verificar se o
  nosso split de 60 fps duplica algum desses efeitos; já tivemos um bug de flicker
  (`roadmap-ate-o-titulo.md:3163`).

### EthanB100: `pvr_c3d.c` (todas as 5.256 linhas) [SUBAGENTE]
- **Rastreamento de VRAM por época de página**: `g_vram_epoch[VRAM_SIZE>>12]` conta escritas
  por página de 4 KB; um cache de 1.024 texturas chaveado por `(tcw, tsp&0x3F)` revalida só
  quando a época das páginas, os bytes da textura ou a paleta mudam; carimbo por quadro
  evita revalidar duas vezes (`:478-544,671-788`). A mesma ideia serve para qualquer cache
  de textura chaveado por endereço, como o nosso.
- **Contador de geração por textura** (`Tex.gen`): um TCW pode ser reutilizado com
  conteúdo novo, então o hash do HUD mistura `tex->gen` (`:2487-2647`).
- **Texture hold** (`frame_clobbered`, `:790-828`): se ≥ 64 páginas (256 KB) foram
  sobrescritas e ≥ 4 polígonos texturizados batem nessas páginas, descarta o render
  (no máximo 2 seguidos); evita um quadro de lixo em cargas de fase.
- **Fringe de texto** (`text_fringe`, `:580-611`): dá aos texels de alfa 0 a cor do último
  texel de tinta, para o filtro bilinear misturar só cobertura. Reconhece janelas de texto
  por cabeçalho PCW e `z ≈ 0,8333` (`:1516-1572`), heurística específica do SA.
- **Cut-out** de cartões translúcidos (`:1574-1656`): converte translúcido de folhas em
  teste de alfa ≥ 0x80 com escrita de profundidade, mais um segundo passe suave; resolve
  ordenação ao custo de qualidade.
- **Estado de desenho por lote**: chaves de combiner de 7 bits, depth, blend e alfa
  cacheados com sentinela "desconhecido" (0xFF) e só reenviados se mudam
  (`:1060-1192,3352-3398`); índices u16 com janela de base a cada 21.845 triângulos
  (`WIN_TRIS`); capacidade 48.000 triângulos e 8.192 lotes (pico observado 3.098 lotes e
  15.540 triângulos num replay).
- **Fog por tabela**: 128 entradas de `0x5F8200` dobradas em 65 linhas de visibilidade +
  inclinação, enviadas por uniform só se mudam (`:1285-1300,1962-2031`). O GLES1 não tem
  fog por tabela; só linear/exp ou uma textura de rampa.
- **Viés de mip** (`k_dadj_bias[16]`, `:964-1026`) e viés de LOD plano por resolução
  (`:2649-2705`): `-256·log2(max(w/(top_w·s), h/(240·s)))` em 1/256 de nível, nunca
  positivo. Mipmaps decodificados do VRAM, até 8×8 no PICA; GLES1 aceita todos os níveis.
- **Apresentação** (`present_inner`, `:5065-5256`): mostra o render cuja origem de
  framebuffer `FB_R_SOF1` o jogo aponta (não todo render); cai para "framebuffer
  estático" após mais de 30 campos sem render; buffers de vértices/índices em dupla
  alternados por XOR; texturas e vértices em voo recebem tempo de vida por contador de uso e
  só são liberados após o fim do quadro que os usou.
- **Watchdog de GPU** (`:4630-4832`): `C3D_FrameBegin` sem prazo é trocado por laço
  não-bloqueante com `gspWaitForAnyEvent`; após 1.000 ms registra a fila, após 2.000 ms injeta
  um preenchimento de memória para recuperar uma interrupção perdida, após 3.000 ms lê
  registradores de hardware; só ajuda se a interrupção foi perdida. Depende do layout
  interno do citro3d 1.7.1. **Guarda de crash-loop**: antes de uma feature arriscada
  (estéreo) grava um marcador no SD ("trying") e confirma depois ("ok"); um congelamento
  deixa "trying" e o próximo boot desliga a feature (`:4437-4584`). Para nós: padrão de
  breadcrumb antes de uma feature que pode travar o aparelho.
- Limites declarados: vários retornos antecipados de `pvr_c3d_init` vazam alocações já
  feitas; `xoff[1024]` estático não é reentrante; o descarte de lotes por buffer cheio
  corta justamente a lista translúcida (o topo da cena).
- **Harness `gpu_ab`**: 19 knobs (nomip, ssaa_off, fog_off, ofs_off, ramp_off, bottom_off,
  clear_all, clear_none, opaque_only, trans_only, tex8, nearest, nth2, empty, restate,
  retex, nocacheclr...), janelas de 40 renders em A B B A, relatando média, mediana, p90 e
  máximo de ms de GPU. É uma lista pronta de testes de custo para o Adreno.

### EthanB100: warp e scene-skip [SUBAGENTE]
- **Constantes de warp** (confirmadas por mim em `warp.c:150-182,1287-1288`): `CALM_FRAMES 30`,
  `FORCE_FRAMES 600`, `REJECT_FRAMES 600`, `REQ_TIMEOUT 4800`, `START_LATE 3600`,
  `HANG_FRAMES 4800`, `NEUTRAL_MAX 10`, `LIVES_MIN 4`, `PRESS_LEN 2`, `PAUSE_EVERY 60`,
  `MENU_UP 30`, `MENU_OK 50`, `DRIVE_TRIES 4`, `QUIT_AGAIN 60`, `LOST_FRAMES 2`, `LOST_MAX 3`.
  Endereços `SA_V_*` em `sa_vars.h` [LIDO POR MIM]: modo de jogo `0x8C7608B0`, estado de
  fase `0x8C7492F4`, fase/ato `0x8C7492FA/FC`, próxima fase/ato `0x8C749302/04`,
  personagem `0x8C749308`, entrada `0x8C749306`, pedido de saída `0x8C19DD64` (3 = vai para
  a próxima), evento `0x8C19C030`, vidas `0x8C752B20`, jogador 1 `0x8C78C5A8`, "sem
  seguidor" `0x8C78C18C`, cursor do pause `0x8C74930C`, demo `0x8C1BFD60`.
- **Máquina de estados**: IDLE → ARMED → REQUESTED. Arma-se após 30 fronteiras de jogo
  livre calmo, ou força após 600; se o pedido não é tomado, é retirado devolvendo os valores
  antigos; se o jogo sobrescreve `next_level/next_act` durante o fade, reescreve.
  Mudança de fase **dentro** da mesma fase só é "direta" nos campos de aventura (níveis
  26, 29, 32, 33, 34); estágios, chefes e subjogos roteiam por um campo, porque uma troca
  de ato direta em Twinkle Park 2, Ice Cap 3→2 e na mesa de pinball de Casinopolis não
  iniciou as tarefas da seção (jogador caía do céu, sem chão nem bola).
- **Trocar de personagem** só é seguro passando pelo "story start" do título (escreve
  personagem, índice, `last_story=0`, prev/level/act e modo `0x10`), porque as animações e
  texturas carregam em `ChangeCharacter`; escrever no meio de um carregamento perde a escrita
  e deixa a tela preta (por isso o teste `between_frames` sobre o `pc` do SH-4).
- **Upgrades**: 12 bytes de flags de evento em `0x8C799860 + n` (ex.: Light Speed Shoes
  `0x8D`, Crystal Ring `0x8E`, Ancient Light `0x9F`, Jet Anklet `0xCD`, Shovel Claw `0x119`,
  Long Hammer `0x152`), gravados antes do init do jogador (`0x8C06C290`) e só enquanto o
  arquivo de save está fechado.
- **Scene skip**: pula filme escrevendo `1 → 4` em `0x8CECF044`; pula cutscene escrevendo
  no quadro de reinício abaixo da pilha da thread da cena (11 palavras, `SK_THREXIT
  0x8C0999EC`, `SK_ENDFN 0x8C049744`) o que a rotina dormente `0x8C049A12` faria. Lista de
  permissão de escrita, defer enquanto `lstate == 4`, descarte após 120 campos. Em save do
  jogador só passam 5 cenas provadas (EV0001, EV0030, EV0060, EV0080, EV00D0), cada uma
  com hash de janela de 256 bytes e bytes de contexto; 5 eventos negados (0053, 006B,
  009C, 00C4, 00E1); a tabela de reparo tem 11 linhas e só a EV0001 tem janela medida.
  Antes da primeira escrita num save aberto, copia o arquivo do cartão (`vmu_sd_skip_copy`);
  se a cópia falha, recusa.
- **Para o Zeebo**: a máquina de warp é uma ferramenta de **teste** para chegar a qualquer
  fase; no decomp nativo o equivalente seria chamar `SetNextLevelAndAct` e `exit_req = 3`
  diretamente no ponto do laço principal onde o jogo espera, sem checar `pc` do SH-4. O
  scene-skip **não** se copia: depende de quadros de pilha do SH-4 (`fr12-fr15`, `mach`,
  `macl`, `gbr`); o equivalente seria um goto/flag para o fim da função da cena.

### EthanB100: clipping (`ninja_native.c` 1739-2773) [SUBAGENTE; trechos conferidos por mim]
- É uma emulação exata de código SH-4 (walker em `0x8C037CCC-0x8C0382AB`, clipper em
  `0x8C037EE0-0x8C0382AB`), não um algoritmo novo; documenta o algoritmo original do SA1.
- **Conferido por mim** [`ninja_native.c:2409-2417, 2587-2593, 2339-2343, 2635-2652`]:
  o clipper corta contra **um plano só** (valores de `1/z` comparados com 1,0: aresta
  cruza se `(1.0 > zp) XOR (1.0 > zc)`); o parâmetro é `t = (f0 − f1) / (f2 − f1)`;
  `CL_BYTES 0x3CC`, `CL_HASH 0x5C7F6A2D`; a saída é um strip de 3 ou 4 vértices na ordem
  0, 1, 3 (omitido se só 3), 2, com `PCW 0xE0000000` nos primeiros e `0xF0000000` no último.
- [SUBAGENTE] O walker marca cada vértice com bits de "fora" (`!(1/z>0)`) e "além" (`1/z>1`);
  triângulo todo dentro vai direto; todo fora é descartado; o resto vai ao clipper, que
  trabalha em espaço de visão reconstruído a partir da tela (`z = 1/(1/z)`, 3 divisões por
  triângulo), faz lerp em float de y, x, u, v e lerp de cor em 8.8 inteiro, e reprojeta com
  `1/z = 1`. Sugestões do subagente para C simples, **inferências não validadas**: pré-calcular
  `1/fr14`, `1/fr15` por quadro, comparar o padrão de bits IEEE em vez de float no
  soft-float, e evitar a divisão `z = 1/(1/z)`.
- **Não lido**: as definições (`CW_*`, `NOFIT`, `FCANON`, `sq_vertex`) e os valores em
  `0x8C038F10` e `0x8C038F20`; eu confirmei só `NOFIT` em `native_common.h:45,48` e
  `STOP_NOW` em `game_native2.c:115`. A conclusão "o lerp de cor cabe em 32 bits" depende
  do valor de `0x8C038F20`, que ninguém leu.

### Resíduos de leitura depois desta rodada
- Não lidos nesta rodada: `dsp.h`/`dsp.cpp` (custo real do DSP por passo), `pvr.h/.cpp`,
  `pvr_tex.c` (decodificadores de textura), `texels.h` (layout tileado), `sawarp.h`,
  `scene.c`, `ninja_native.c` 1-1738 e a implementação de `gs_refine`/`tsort` em `ta.c`.
- Os leitores desta rodada não rodaram nada: nenhum número de desempenho dos projetos foi
  medido por nós.

### Implicações novas para o Zeebo (a validar)
- **fps60**: auditar o fonte do decomp contra a lista de estado uma-vez-por-quadro do item
  acima antes de ampliar o nosso split de 60 fps.
- **Texturas**: o rastreio por época de página, o contador de geração e o "texture hold" são
  ideias diretamente aplicáveis a qualquer cache de textura chaveado por endereço; só se
  justificam no Zeebo se o nosso `ztexture.c` revalida por conteúdo (não verificado).
- **Watchdog**: laço com prazo em vez de espera infinita e marcador de pré-recurso no SD,
  em estilo de "crash-loop guard", para qualquer feature gráfica arriscada no aparelho.
- **Som**: o mixer deles é inviável em soft-float sem reescrita (muitos `pow` e `double` por
  amostra); no Zeebo seguimos com SFX pré-renderizados e MP3/ADPCM por `IMedia`. Só a
  decodificação ADX/ADPCM inteira é aproveitável como referência.
- **Filmes**: o `movie_picture` não descarta quadros; se o nosso caminho de FMV tem o mesmo
  desenho (não verificado), um decodificador lento vira rajada, não perda de quadros.
- **Ferramenta de teste**: uma versão nativa do warp (chamar o próprio setter do jogo no
  topo do laço) daria acesso a qualquer fase/personagem para os gates de hash e demos.

## 6.3 Débito técnico registrado (14/12)

Dois itens abertos por esta análise. Nenhum foi corrigido nem testado; ficam registrados
aqui para não serem redescobertos.

### DT-3DS-1: `char` sem sinal no build ARM (`-fsigned-char` ausente)
- **Evidência**: `arm-none-eabi-gcc` define `__CHAR_UNSIGNED__` (medido com `-dM -E`); o
  `game.mk` e o `Makefile` não têm `-fsigned-char`; o `char` do SHC tem sinal e o fork
  3DS compila com a flag. Sobre os 4.092 comandos reais de `make -f game.mk -n -B`,
  41 arquivos distintos geram código diferente (lista na seção 3.5), incluindo
  `src/path/curve.c`, `src/event/event.c`, `modules/stg08/snow_trail.c`
  (`icecap_trail_create(char player)`), `modules/al_race/race_rival.c` e código nosso
  (`ports/zeebo/zlive.c`, `zshim.c`, `zshinobi.c`, `engine/native/names.c`).
- **Estado**: nenhum efeito observável demonstrado; o risco é latente.
- **Como fechar**: rebuild com `-fsigned-char` (o `build.sh` trata rebuild limpo como
  operação que pede aprovação), rodar `hash_ref.sh`, os gates de demo e `check.sh`;
  comparar. Se os hashes não mudarem, registrar como inofensivo e decidir se mantém a
  flag por fidelidade ao SHC. Se mudarem, `git bisect` por arquivo entre os 41.
- **Pendente antes**: rastrear os chamadores de `icecap_trail_create` e a lógica de
  `race_rival.c`, que não foram lidos.
- **Prioridade sugerida**: média (baixo custo, risco de erro silencioso).

### DT-3DS-2: culling de face ausente em `zlive.c`
- **Evidência**: o cabeçalho de `zlive.c` diz "sem culling de face"; as únicas chamadas em
  `zstrip.c` são `glDisable(GL_CULL_FACE)` (linhas 3410 e 3505); nenhum arquivo do port usa
  `NJD_FLAG_DOUBLE_SIDE`, embora `sdk/ninja/njModel.c:5033` o trate. O fork 3DS liga
  `GPU_CULL_BACK_CCW` para materiais de face única (`SA_MAT_CULL`, `records.c:1402`, só
  modelos Ninja) e não escreve profundidade em blends; sem isso uma forma translúcida
  mostrava o interior através do exterior.
- **Estado**: hipótese; o cabeçalho pode estar desatualizado e não houve comparação visual
  com o PC.
- **Como fechar**: capturar uma cena com translúcidos de face única (por exemplo, efeitos
  e formas de vidro/água) no PC e no zeebx e comparar; se divergir, ligar o culling por
  `NJD_FLAG_DOUBLE_SIDE` só para modelos Ninja (mesma condição de `records.c:1402`), desligar
  escrita de profundidade em blends e validar o sentido do enrolamento no GL ES.
- **Prioridade sugerida**: baixa-média (correção visual barata se confirmada).

## 7. Limites e erros corrigidos durante a análise

- A primeira versão desta análise afirmou "já chegamos a 30 fps em fases leves" sem
  conferir; os números reais (roadmap-ate-o-titulo.md:3175-3183) são medidos no **zeebx**:
  cutscenes e vídeo ~30 fps, fases como Hot Shelter, Ice Cap, Speed Highway, Red Mountain e
  Emerald Coast em 28-29 fps, Windy Valley com E-102 em 19,8 fps. Não são do aparelho.
- Afirmei que o NaN já estava tratado em `zlive.c` sem ler; confirmado depois
  (`fixf`, linhas 628-636).
- Afirmei que o Zeebo é single-core e que não havia o gancho TMU1; ambos eram inferências
  e ficaram **sem verificação**.
- O relatório O01 foi citado como "pendente" com base num documento de 03/12; relatórios
  posteriores não foram relidos.
- Nada foi executado nos dois repositórios clonados; os números deles vêm dos textos
  deles (Azahar ou console próprio).
- Os endereços de RAM e o disco desses projetos são da versão **PAL** (EthanB100) e do
  upstream **JP HDR-0001** (falconnor4 e nós); nada de endereço se transfere sem checagem.
- Teste de `char` refeito (14/12) sobre os 4.092 comandos reais: 41 arquivos distintos, 5
  falhas de parser resolvidas à mão, ver 3.5.
- Segunda auditoria (14/12): corrigi neste arquivo o motivo dos 3 arquivos que não
  compilaram, a contagem de arquivos do teste de `char` e o seu limite (originais, não as
  cópias patched/rebased), a afirmação sobre `release.sh`, a comparação com `zrebase`, o
  sinal de `char` no GCC para SH-4 (não verificado) e acrescentei licenças, vídeo e o
  detalhe do `SA_MAT_CULL`.
- Nada foi alterado no nosso código nem commitado.
