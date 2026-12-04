# Relatório de oportunidades de otimização — Sonic Adventure → Zeebo

Data: 03/12/2026. Escopo: `ports/zeebo`, branch `zeebo-port`, base `da52d63`.

## 1. Objetivo e método

Identificar oportunidades agressivas de reduzir custo de CPU, submissão gráfica, geometria, pixels e pausas de carregamento sem assumir que existe um gargalo único. Priorizar a qualidade Dreamcast como referência, mas estudar também perfis opcionais com perda visual controlada. Não foram alterados código, assets, referências de hash ou configurações neste estudo.

Evidências são distinguidas como **[CÓDIGO]** leitura do estado atual, **[HISTÓRICO]** resultado já registrado em documentação, **[HARDWARE]** dump ou foto do console real, **[FONTE]** afirmação de documentação externa e **[HIPÓTESE]** candidato ainda não medido. Números históricos não são uma execução nova e não implicam ganho no aparelho. Documentos antigos podem descrever um estado anterior ao atual.

## 2. Ponto de partida

- **[HISTÓRICO]** `roadmap-ate-o-titulo.md:3115-3117`: baseline no zeebx de 948,1 s, 26.481 quadros, abertura e 12 demos attract, 640×480 e draw distance 50%. Windy Valley com E-102 foi a cena mais pesada documentada: Work 40,0 ms/quadro, Step 24,0 ms, ZLive 13,7 ms, 1.228 draws e 21.325 vértices 3D por quadro. Estes valores pertencem à build e ao perfil daquela medição, não à versão atual.
- **[HISTÓRICO]** `roadmap-ate-o-titulo.md:3170-3181`: comparação com outra build e perfil `MODO PS1 + HUD 480P`, 945,4 s e 34.522 quadros. Como muda várias coisas ao mesmo tempo, o ganho agregado não pode ser atribuído isoladamente a resolução, distância ou uma otimização específica.
- **[HISTÓRICO]** `roadmap-ate-o-titulo.md:3191-3201`: maratona posterior eNAND de 952 s e 34.691 quadros, 0 faults/TRAPs reportados; Windy Valley Work 37,1 → 35,9 ms entre os perfis comparados. Em outro ensaio de Emerald Coast, a frente de colisão/matemática reduziu instruções ARM de 7.109 M para 4.908 M com `hash_ref: IGUAL`. São números do zeebx, não tempos diretos da CPU ou GPU do console.
- **[CÓDIGO]** `zlive.c:1083-1086`: o ajuste `drawdist` afeta descarte de desenho; o comentário declara que colisão, placement e lógica que consulta o far original não são alterados. Os testes específicos em `zlive.c:1151-1175` usam profundidade do centro e raio, mas isso não descreve todos os caminhos de culling: `src/draw/model.c:218-271` já testa a esfera também contra os limites laterais e verticais da janela. Avaliar cobertura de chamadas e o custo incremental antes de propor outro teste de frustum.
- **[CÓDIGO]** `zlive.c:787-794` e `zstrip.c:1416-1480`: cache de strips expandidos e VBO opcional para geometria estática já existem. `zstrip.c:2469-2528` e `ztexture.c` já contêm caminhos de texturas paletizadas e mipmaps; não propor sua criação como se nada estivesse implementado.
- **[CÓDIGO]** `zstrip.c:185-204` já implementa `res3d=auto` com média de tempo de trabalho, limiares e cooldown. O16 é extensão possível dessa política, não a criação inédita de resolução dinâmica.
- **[CÓDIGO]** `zlive.c:1670-1675`: `zfeat_mode` retorna o padrão durante `demo_playing` ou `event_in_control()`. As demos attract não medem o efeito dos toggles de features que passam por essa função; gameplay controlado é indispensável para esses testes.
- **[CÓDIGO]** `zstrip.c:29-34,2013-2110`: `Z_TJOIN` está desligado por padrão. `otimizacoes-propostas.md:271-286` relata que uma tentativa antiga de unir strips translúcidos poupou chamadas, mas desenhou triângulos espúrios; o mesmo documento relata batching opaco já efetivo naquela cena histórica. Não extrapolar essa proporção para todas as fases.

## 3. Memória: fontes e limites conhecidos

- **[FONTE]** Zeebo Developer Guide 0.97, §§ 2.1, 3.1 e 5.1: 32 MB SMI e 128 MB EBI de memória física, além da SRAM IMEM da GPU; o guia afirma heap de 32 MB e que o binário ocupa parte dele. Esse limite é uma recomendação/afirmação documentada para a plataforma e versão descritas; não está estabelecido como teto universal para todo firmware e contexto.
- **[FONTE]** cópia local da wiki TripleOxygen: `~/projects/zeebo/research/sources/tripleoxygen-wiki/console__zeebo__mapa_de_memoria.txt` cita SMI físico em `0x00000000`, SMEM em `0x01F00000` e EBI1 físico em `0x10000000`, citando mapa de outro aparelho MSM e alertando que alguns periféricos precisam de confirmação. `console__zeebo__mmu.txt` apresenta dumps de tabelas do sistema original. Endereço físico não é permissão de uso por app BREW; não acessar esses intervalos diretamente.
- **[FONTE]** `console__zeebo__jogos_e_aplicativos.txt:14,38,79` atribui, respectivamente, 32,67 MB e 35,4 MB a requisitos de nó livre em `minmemnode.dat` para Bejeweled Twist e Ridge Racer. São requisitos reportados pela wiki, não prova de pico efetivamente alocado por esses jogos.
- **[HARDWARE]** foto do diagnóstico do Cave Story enviado pelo usuário, `~/.hermes/images/clip_20261203_231447_1.png`: `RAM 31882K MAIOR 31792K DE 40959K`; o próprio port Cave Story interpreta os campos. Ainda falta consultar seu código para confirmar semântica exata. Não é uma medição com SA1; a diferença entre total e livre não é toda necessariamente consumo do jogo.
- **[FONTE]** `AEEStdLib.h`, documentação de `GETRAMFREE`: retorno = heap livre; `pdwTotal` = heap total do dispositivo; `pdwMax` = maior nó alocável no momento. Pode ser possível uma alocação maior após coalescência ou liberação de caches. Não se pode supor que o HUD de Cave Story use essa chamada sem examinar seu código.
- **[HISTÓRICO]** no log `~/Downloads/Sonic Adventure 1 (Zeebo eNAND) long playthrough until windy valley mid game.log`, 148 linhas `tprof_win` trazem mínimo observado `ram=58944` KiB; em `stg=2-2`, faixa 59.690–59.780 KiB. No código local do zeebx consultado, `GetRAMFree` usa heap de 64 MiB e a imagem do módulo é mapeada separadamente; não interpretar os ~58 MiB livres como RAM disponível no console. A versão exata do binário que produziu o log não foi verificada.
- **[PENDENTE]** medição de `GETRAMFREE` e maior bloco com o próprio SA1 no Zeebo real, por fase, sem afirmar que basta subtrair o tamanho do `.mod` do número de outro aplicativo. Texturas, alocações de driver, fragmentação, sistema e firmware precisam ser avaliados.

## 4. Carteira de oportunidades

Prioridade indica ordem de investigação, não benefício já provado. Cada mudança deve ter variante desligável, métrica própria e reversão simples. Preservar física, progressão, coop, RNG, ciclos e cutscenes salvo autorização explícita.

| ID | Oportunidade | Principal alvo | Estado / prioridade |
|---|---|---|---|
| O01 | Diagnóstico de memória e tempos no SA1 real | Base de decisão | P0, medição pendente |
| O02 | Instrumentar caches, visibilidade e submissão por cena | CPU/driver | P0, instrumentação parcial existente |
| O03 | Descarte lateral conservador e tamanho projetado | CPU + GPU | P1, hipótese |
| O04 | Cache de modelos por geração, evicção seletiva | CPU, pausas, correção | P1, hipótese; caches já existem |
| O05 | Colisão: índice espacial e dados pré-calculados | CPU de gameplay | P1, hipótese após otimizações existentes |
| O06 | Reduzir overhead de strips translúcidos | CPU/driver | P1, tentativa anterior falhou visualmente |
| O07 | PVS/setores e oclusores conservadores | CPU + GPU | P1/P2, hipótese por fase |
| O08 | Lotes estáticos espaciais offline | CPU/driver | P1/P2, extensão do scache/VBO existente |
| O09 | LOD de malhas e cenário | CPU + vértices | P2, impacto visual controlado |
| O10 | Impostores/billboards para decoração distante | CPU + vértices | P2, impacto visual/overdraw |
| O11 | Efeitos, partículas e animação em níveis de detalhe | CPU + GPU | P2, toggles e parte do LOD já existem |
| O12 | Point sprites e matriz de textura | CPU/submissão | P2, extensão anunciada; uso/ganho não comprovados |
| O13 | ATITC, atlas e escolha de resolução de textura | memória/banda | P2, pipeline/ganho pendentes |
| O14 | Pacing, trabalho incremental e pré-carregamento | picos | P2, hipótese |
| O15 | PGO, layout e especialização de hot paths | CPU | P2, hipótese; evitar flags globais inseguras |
| O16 | Qualidade dinâmica com orçamento por quadro | CPU/GPU | P3, perfil opcional |
| O17 | Investigar e corrigir desvio de trajetória nas demos gravadas | Determinismo de gameplay | P0, relato do usuário; causa e reprodução ainda não verificadas |

### O01 — Medição real de RAM, quadros e velocidade

- Registrar `GETRAMFREE` (livre, total e maior bloco), mínimo livre e falhas de alocação em boot, pós-carga, cenas pesadas, transições e após retornar ao menu. Confirmar também qual aparelho/firmware, build e perfil estão em uso. O port já consulta `GETRAMFREE` em `app.c:91-98,314-326`. Em `app.c:490-497`, `hud_max` é consultado mas não é passado ao HUD; `zhud.c:1471-1474` usa 32/64 MiB como aproximação quando o total retornado é inválido. Essa barra de fallback não é medição de total real.
- Coletar tempos de frame, Step, ZLive, IO, chamadas GL e contadores separadamente. `tprof` agrega janelas; melhorar granularidade/percentis só se necessário e comparar profiler ligado/desligado.
- Não interpretar duração em torno de `glDrawArrays` como tempo exclusivo da GPU: GL pode enfileirar trabalho. `eglSwapBuffers` pode incluir VSync e espera. Experimentos de sincronização devem ser temporários e rotulados porque alteram o pipeline.
- Verificar FPS, taxa de lógica e velocidade do jogo separadamente, como no Cave Story; não presumir que FPS baixo implique câmera lenta. Registrar também picos de loading e fragmentação.
- Aceitação: tabela por cena e build, dados brutos preservados e distinção entre Zeebo físico, zeebx e relógio real do host. Nenhum resultado do emulador é apresentado como medição da GPU física.

### O02 — Perfis e contadores acionáveis

- Medir, por cena e janela: objetos considerados e descartados por motivo, vértices, draws por categoria, trocas de textura/estado, hits/misses, bytes de caches, evicções, uploads e reconstruções. Contadores baratos e sem logs por objeto em release.
- Comparar Emerald Coast, Windy Valley, Mystic Ruins, Speed Highway, água/transparências e uma área interna. A maratona identifica regiões; cenas curtas com trajetórias controladas isolam hipóteses. Guardar versão do `.mod`, assets, configuração, emulador e roteiro.
- Aceitação: contas reproduzíveis e overhead quantificado. Não inferir tempo físico a partir de contagem de instruções do guest.

#### Matriz A/B mínima com controles existentes

Manter o mesmo roteiro, perfil e modo de FPS; confirmar que a cena, câmera e estado são equivalentes. Comparar uma mudança por vez contra `PADRAO DC`, depois combinações. As opções e os perfis existentes estão em `ports/zeebo/README.md:65-123`.

| Comparação | Variável | O que informa / limitação |
|---|---|---|
| Distância de desenho | `drawdist=100` versus `50` e `25` | Investiga descarte de geometria distante; registrar pop-in e custo de CPU/submissão. Não reduz necessariamente simulação ou colisão. |
| Resolução da superfície | `dynres=100` versus `50`, mantendo os demais valores | Sonda custo sensível a pixels, mas modifica também HUD/superfície; a conclusão sobre GPU não é isolada. |
| Resolução só do 3D | `res3d=100` versus `50`, com `dynres=100` | Mantém HUD nativo, mas introduz cópia/composição: qualquer ganho ou perda inclui esse custo extra. Medir a dimensão efetiva no HUD. |
| Features | Cada toggle da página 2 isoladamente | Medir em gameplay, porque `zfeat_mode` força padrão em attract/eventos. Verificar os objetos preservados pelo gameplay em `submenu-features-fases-zmenu-2026-12-02.md`. |
| Textura e visual | `bpp=32` versus `16`/`8`/`4`, `filter` e `fastalpha` separadamente | `bpp` vale na próxima carga de texturas; separar carga/upload de custo contínuo, além de registrar qualidade e transparência. |
| Animação | `anim` e `weld` separadamente | Avaliar CPU, reconstruções de malha e aparência; testar também cutscenes e personagens, sem presumir equivalência visual. |

O objetivo inicial de 30 FPS corresponde a aproximadamente 33,33 ms por quadro apresentado, mas a espera de VSync e o escalonamento em dois passos devem ser analisados à parte. Ao atingir esse teto, comparar tempo útil, cauda e quedas, não apenas FPS médio. Os resultados da matriz ainda não foram medidos neste relatório.

### O03 — Culling antes de percorrer o modelo

- Primeiro mapear quais chamadas já passam por `draw_in_view` e pelo teste lateral/vertical existente em `src/draw/model.c:218-271`; medir apenas o trabalho ainda evitável em caminhos que passam por `zlive.c` e nas hierarquias. Preservar os limites originais, inclusive as particularidades de compatibilidade documentadas nesse código, além dos casos `NJD_CONTROL_3D_NO_CLIP_CHECK`.
- Estudar esfera/AABB conservadora contra laterais da câmera, hierarquias e blocos de cenário antes de matrizes, animação e preparação de strips apenas onde a cobertura atual não basta. Preservar objetos que cruzem o frustum.
- Testar descarte de detalhes cujo raio projetado seja subpixel, apenas como perfil visual opcional; excluir objetos de gameplay, HUD e marcadores. Acrescentar margem e histerese contra pop-in.
- Medir testes de culling versus desenhos e instruções evitados. Não interromper atualização ou colisão apenas porque o objeto não está visível.

### O04 — Cache de geometria, invalidação e orçamento

- `zlive.c:605-606,658-708`: `mcache` usa arena de 2 MiB; quando falta espaço, a tabela é invalidada integralmente. O checksum amostra primeiro, meio e último ponto; uma alteração em outros vértices pode passar despercebida. **Isso é risco por leitura, não bug reproduzido.** `scache` também pode limpar tudo ao encher (`zlive.c:920-955`).
- Instrumentar resets, reconstruções, tempo e bytes, incluindo mudança de fase. Comparar arenas maiores com evicção seletiva ou partição por fase; respeitar o maior bloco livre e o orçamento real.
- Investigar versão/geração explícita para cada malha mutável, cobrindo posições, normais, morph e weld, após rastrear todos os escritores e ciclo de vida. Fazer teste de deformação apenas de vértice não amostrado e regressão visual antes de alterar o mecanismo.
- Aceitação: sem dados obsoletos, sem aumento incontrolado de RAM e com benefício medido; casos de falha de alocação mantêm fallback funcional.

### O05 — Colisão e consultas espaciais

- Medir hotspots remanescentes após T20/T24. Avaliar grade espacial, BVH ou partição por setor pré-calculada para selecionar menos triângulos em `world_list_near`, `polygon_collect_near` e consultas relacionadas; manter ordem de candidatos quando ela afetar resultados.
- Pré-calcular informações invariantes por triângulo, se a paridade permitir. Malha de colisão simplificada é opção agressiva distinta, de risco alto: exige auditoria de paredes, chão, inimigos, plataformas, câmera, saltos e movimentos rápidos.
- Testes diferenciais com entradas limítrofes, hashes/traços de estado, demos e cenas controladas. Não desligar `collision_register` de objetos distantes somente pela distância ao jogador: outros atores podem precisar deles.

### O06 — Translucência e submissão

- Preservar ordem de profundidade e estado: reordenar por textura em geral muda blending. Investigar união apenas de strips consecutivos compatíveis com degenerados corretos, orientação/paridade, depth, textura, wrap e blend iguais.
- O experimento antigo está documentado em `otimizacoes-propostas.md:271-286`; medir novamente na build atual. Comparar número de draws, cópias, instruções e imagens, incluindo interseções, efeitos e HUD. Validar o custo no aparelho.
- Não ligar `Z_TJOIN` existente esperando correção automática: a tentativa histórica produziu pixels errados.

### O07/O08 — Visibilidade espacial e geometria pré-processada

- Para interiores e gargalos de cenário, gerar PVS conservador por sala ou setor, com portais; em áreas externas avaliar poucos oclusores grandes. A posição/câmera dinâmica deve ativar todos os setores potencialmente visíveis. Uma oclusão por software pesada pode custar mais do que economiza.
- Fundir objetos estáticos por setor e material, sem criar um lote de fase inteira que destrua o culling. Preparar dados/índices em formato adequado offline; avaliar pressão de RAM, VBO e alterações de estado. O port já dispõe de scache/VBO: medir o ganho incremental, não contabilizar como nova implementação.
- Preservar objetos animados, transparentes, superfícies em ordem sensível, z-fighting e recursos dinâmicos. Testes com câmera livre, mudanças de sala e comparação com Dreamcast/zeebx.

### O09/O10 — Simplificação visual e impostores

- Criar níveis de geometria para blocos grandes, árvores e construções; escolha por tamanho projetado e distância, com histerese. Conservar colisão e lógica originais. Medir contagem de vértices, CPU, chamadas e imagem nas mesmas cenas.
- Para decoração distante, testar billboard único, cruzado ou conjunto de vistas; conservar silhueta e parallax onde possível. Transparência e áreas recortadas podem aumentar overdraw, custo de textura e pop-in. Não substituir elementos interativos nem presumir que 2D é sempre mais barato.
- Preservar padrão Dreamcast e disponibilizar nível agressivo opt-in. Assets derivados devem ser gerados localmente e não incluídos no repositório se proprietários.

### O11/O12 — Efeitos, partículas e animação

- O menu já controla pegadas, flora/fauna, clima, multidões, espelhos/água, sombras, glare e IA do parceiro. Medir cada categoria separadamente em gameplay: durante attract e eventos `zfeat_mode` força padrão.
- Antes de remover qualquer coisa, conferir `submenu-features-fases-zmenu-2026-12-02.md:45-53,61-73,169-178`: carros de `stg04` são obstáculos, o espelho de Lost World é puzzle e o retorno de `shadow_draw()` pode posicionar fisicamente personagens/inimigos. Pular apenas o desenho quando houver dependência lógica.
- Atualizar animações cosméticas distantes em cadência reduzida e interpolar quando compensar; pré-compor camadas e simplificar reflexos/sombras distantes. Não reduzir a frequência da física principal nem alterar a lógica de personagens interativos sem teste de gameplay.
- Os dumps do Pedro anunciam `GL_OES_point_sprite`, `GL_OES_point_size_array` e `GL_OES_draw_texture`; anúncio não comprova desempenho, aparência ou acesso pela interface usada. Experimentar point sprites para neve/poeira e matriz de textura para efeitos simples, com fallback. `apis-graficas-zeebo-2026-11-25.md:207-214` documenta um estado histórico do zeebx em que point sprites eram no-op: confirmar versão antes de usar em testes comparativos. `glDrawTexOES` pode ser uma chamada por sprite, portanto não é automaticamente melhor que batching.

### O13 — Texturas e banda

- ATITC é anunciado nos dumps de hardware e descrito no guia; avaliar codificador offline, compatibilidade do upload, tratamento de alfa, qualidade e footprint. Implementação e ganho no port ainda não foram demonstrados por este relatório.
- Escolher resolução segundo uso e projeção; agrupar por atlas quando preservar UVs, wrap e bordas/mips. Medir se menor quantidade de binds compensa desperdício de memória e necessidade de padding.
- Já existem 16 bpp, formatos paletizados e mipmaps no port atual. Comparar combinações por cena, sem tratar mipmap como gratuito nem afirmar que toda textura maior que certo cache causa miss. O alegado cache de 8 KiB não foi confirmado pelo guia (`roadmap-otimizacoes-deepseek.md:21`).

### O14 — Picos, IO e ritmo

- Medir duração de carregamentos, descompressão, conversão e upload por fase; distribuir trabalho cosmético e preparar recursos dentro do orçamento disponível, sem causar watchdog nem bloquear o laço BREW. Verificar memória antes de pré-carregar.
- Investigar descarte de trabalho de apresentação em quadro atrasado apenas onde a lógica não dependa de efeitos colaterais. `licoes-ports-dreamcast-qwen.md:67-71` alerta que desenho ocorre dentro do `step` de tarefas; não existe um passe `disp` universal que possa ser simplesmente pulado.
- Garantir cadência de lógica, áudio, entrada e apresentação; não usar FPS do host ou relógio virtual do zeebx como FPS físico.

### O15/O16 — Build e orçamento dinâmico

- PGO/LTO seletivos, organização hot/cold e ajuste por arquivo são experimentos, não ganhos garantidos. `game.mk:55-57` usa `-O2 -fno-tree-vectorize` para o jogo e registra que `-O3` inchou código sem ganho naquele teste. Verificar compatibilidade com linker, overlays, relocação, `elf2mod`, memória, determinismo e geração de perfis para ARM.
- Usar operações inteiras/ARMv6 apenas em caminhos adequados e testados. Evitar `-ffast-math` global na matemática de gameplay; preservar transbordamento, arredondamento e ABI soft-float.
- `res3d=auto` já ajusta resolução do 3D com média móvel, limiares e cooldown (`zstrip.c:185-204`). Como extensão opcional, estudar orçamento para densidade de partículas e atualização cosmética, ou revisar a política existente; não reapresentar resolução dinâmica como inédita. Não alterar taxa de física principal, scripts, cutscenes ou controle; medir custo adicional e oscilações visuais.

### O17 — Desvio de trajetória e sincronismo das demos

**Relato, não causa comprovada:** o usuário observa que trajetos das demos/attracts parecem se desviar ligeiramente e falhar perto do final em várias cenas. Não foi reproduzido nem medido neste estudo; “centímetros” descreve a impressão visual e não uma distância calibrada. Não assumir que os dados de posição dos cenários estejam errados.

**Funcionamento relevante:** `src/progress/demo.c:39-40,92-105,213-256` alterna seis eventos e seis reproduções de controle; eventos sem entrada gravada precisam de diagnóstico próprio. Para as gravações, `src/progress/recorder.c:88-108` lê botões, gatilhos e eixos dos `K_*.bin`; `src/system/pad.c:240,294-342` chama o replay antes de derivar direção e força do stick, incluindo orientação da câmera. A trajetória não é uma lista de posições corrigida a cada quadro. `stage_reset_play` reinicia o RNG com `srand(0)` (`src/stage/stage.c:2396-2414`), mas mudanças na sequência de chamadas ainda podem afetar a simulação.

Cada amostra declarada em `src/progress/recorder.h:19-27` tem 12 bytes: `on` de 32 bits, gatilhos `l/r` de 16 bits e eixos `x1/y1` de 16 bits assinados; `on=0xffffffff` marca o fim. O replay preserva o botão Start físico e deriva `press`/`release` a partir do estado anterior (`recorder.c:93-105`): registrar também essas transições e qualquer Start externo. Comparar por índice de amostra e fase de execução, não por timestamp ou quadro apresentado, que podem ter cadências distintas.

**Candidatos, sem atribuição causal:**

- integridade, versão, ordenação e avanço por tick dos arquivos de entrada gravados; estado inicial e carregamento;
- estouro de `candidates[16]`/`sorted[16]` em `player_collide_world` e `player_collide_pinball` (mais de 16 objetos próximos corrompem a pilha; o 21º sobrescreve o PR salvo). O upstream corrigiu em `4d0154c` e o port aplicou o fix em 04/12/2026 (`docs/upstream-sync.md`). **Hipótese não testada:** se o desvio das demos vem de objetos próximos acima de 16, ele deve mudar ou sumir com a build que tem o fix; comparar a mesma demo antes e depois, por tick.
- conversão de stick, câmera e matemática de orientação/movimento, inclusive detalhes numéricos entre SH-4 e ARM;
- colisões, normais, determinação do chão, execução de tasks ou consumo de RNG; comparar com atenção os caminhos otimizados de `polygon_find_floor`/`polygon_find_heights` em `ports/zeebo/tools/gen_patch.py` e alterações recentes de `acosf`/`asinf` em `ports/zeebo/ninja/libm.c`, sem presumir que sejam responsáveis;
- influência das opções do usuário sobre animação/solda, simulação e câmera, mesmo com as features de `zfeat_mode` bloqueadas em attract. Em `zstrip.c:227-234`, os getters de `weld`/`anim` não contêm essa guarda; há chamadas em `gen_patch.py:703-765,1329-1362,1725-1751`, enquanto `zfpu.c:730` tem uma guarda explícita de `demo_playing`. Isso não prova efeito na trajetória: comparar `weld` e `anim` individualmente com o perfil padrão e separar mudança visual de mudança na posição.

**Plano de diagnóstico e possível correção:**

1. Reproduzir uma cena concreta, começando pela gravação de Sonic em Speed Highway; registrar build, hashes dos `K_*.bin` e assets/disco, perfil, emulador, ritmo e controle. Comparar boot limpo e mesma entrada no original Dreamcast/Flycast e no port, evitando state antigo com código anterior. Comparar o arquivo efetivamente servido ao jogo, inclusive quando estiver num pacote, e repetir para distinguir divergência determinística de variação entre execuções.
2. Conferir os dados gravados e instrumentar por índice de amostra/tick e mesma fase da lógica: botões/eixos/gatilhos, `press`/`release`, posição e velocidade do jogador, ângulo da câmera, estado de colisão/chão, flags relevantes e sequência ou estado de RNG. Guardar também bits brutos de floats para detectar o primeiro desvio pequeno sem arredondamento no log. Comparar a primeira divergência, não somente o instante em que a rota falha.
3. Se a entrada divergir, verificar arquivo, leitura, rebase e cadência; se coincidir, rastrear câmera, matemática, física e ordem de tasks no primeiro tick divergente. Fazer A/B reversível contra versões anteriores e opções visuais; preservação de `hash_ref` no port não prova equivalência com o original.
4. Corrigir a causa comprovada sem trocar arbitrariamente coordenadas, entradas ou hashes de referência. Testar as seis gravações e os seis eventos separadamente, além de gameplay comum, física, colisão e cutscenes; validar em hardware real quando possível. Aceitação: trajetórias e transições equivalentes à referência para as cenas cobertas, ou diferenças justificadas e documentadas; não exigir que uma demo termine de modo diferente do original.

**Ressalva da referência:** `engine/tests/dreamcast.md:19-21` relata no Flycast que cinco demos alcançaram o fim e a do Knuckles reiniciou após 1.046, 654 e 654 amostras tanto no build de teste quanto no disco original. O documento também relata uma comparação de aproximações de ângulo no ambiente SH-4: diferença máxima de uma unidade angular, presente em uma amostra de Amy e duas de Big. Não é uma comparação SH-4 versus ARM nem prova da causa no Zeebo. `engine/tests/stick.c` e `engine/tests/dreamcast.py:52-68` podem apoiar o experimento. Essas observações não confirmam nem descartam o problema observado nas outras cenas; comparar o mesmo disco, demo e condições.

## 5. Protocolo de comparação e gates

1. Fixar `.mod` e hashes/versões de assets, build flags, perfil, cena, câmera, duração, entrada e versão do emulador. Usar repetição e relatar variabilidade; save-state antigo pode conter código antigo e não é substituto de boot limpo após rebuild.
2. Medir baseline e uma variante por vez, depois combinações. Usar a maratona attract como regressão ampla; usar gameplay controlado para os toggles bloqueados em attract e eventos.
3. Comparar mediana, caudas de tempo de quadro, picos, cadência, instruções ARM, draws, vértices, memória e imagens apropriadas. Registrar efeitos do profiler. Distinguir tempo do guest, tempo real do host, tempo de chamada GL e medição de hardware.
4. Executar os gates aplicáveis do port: `host-selftest`, `novfp`, `hash_ref` com a build/flags exigidas e testes de carregamento. `tools/hash_ref.sh:2-5,13-25` compara o fluxo de desenho e não cobre toda a lógica; seu guard exige `DEBUG_TITLE=0` e, sem carimbo válido, apenas avisa por padrão: usar `HASH_REF_STRICT=1` quando exigir prova da variante. Acrescentar testes explícitos de estado e gameplay. Para mudanças visualmente intencionais, preservar a referência original e comparar saída visual separadamente: não atualizar hash para mascarar regressão.
5. Confirmar cenas, controle, física, colisão, áudio, transições, coop e cutscenes; validar hardware antes de afirmar ganho na Adreno. Se faltar Zeebo físico, marcar como pendente.
6. Não excluir caches, assets, dumps nem artefatos existentes sem autorização. Não incluir conteúdo proprietário no Git. Não produzir commit sem pedido explícito.

## 6. Fontes consultadas

- Relatórios anteriores: `debito-tecnico-2026-11-25.md`, `debito-tecnico-lod-draw-distance-2026-11-25.md`, `relatorio-debito-tecnico-2026-11-26.md` e `otimizacoes-propostas.md`.
- Estado e histórico: `roadmap-ate-o-titulo.md:3108-3117,3170-3181,3191-3201`, `zeebo-port-roadmap.md:28-38,90-100`, `../README.md:65-125`.
- Código: `../zlive.c:600-730,787-955,1083-1199,1670-1713`, `../zstrip.c:29-34,1416-1480,2013-2110,2469-2528`, `../app.c:91-98,314-326`, `../game.mk:55-57`.
- Chats e auditorias: `qwen-cpu-zeebo-sessao.md:282-355`, `qwen-cpu-zeebo-uteis.md`, `deepseek-chat-etapas-render-3d-gles1.md:1176-1219`, `roadmap-otimizacoes-deepseek.md:8-28`, `licoes-ports-dreamcast-qwen.md:38-70`, `apis-graficas-zeebo-2026-11-25.md:61-96,207-214`. Chats de modelos são sugestões, não fonte primária de hardware.
- Fonte primária: Zeebo Developer Guide 0.97, §§ 2.1, 3.1–3.1.1 e 5.1: https://www.tripleoxygen.net/files/devices/zeebo/doc/ZeeboDeveloperGuide0.97.pdf; documentação `GETRAMFREE` em `~/projects/zeebo_demoscene/vendor/brew40/sdk/inc/AEEStdLib.h`.
- Wiki TripleOxygen local: `~/projects/zeebo/research/sources/tripleoxygen-wiki/console__zeebo__mapa_de_memoria.txt`, `console__zeebo__mmu.txt`, `console__zeebo__jogos_e_aplicativos.txt`. Wiki do projeto: `~/projects/zeebo-wiki/z33b0tek/pages/3-runtime-aee.md:117-142`.
- Evidência física: `~/Downloads/Telegram Desktop/extensions.txt`, `extensions 2.txt`, `extensions 3.txt`, `extensions 4.txt` e foto do Cave Story citada na seção 3. Dumps GL não contêm medição do heap do SA1.
