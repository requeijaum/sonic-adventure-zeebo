# Requisitos — níveis de conceito e lógica

Modelo V: **conceito** (`SN` necessidades, `CON` restrições) ↔ **aceitação** (`AT`); **lógico** (`LF` funções, `LQ` qualidade) ↔ **teste de sistema** (`ST`).
O nível de tecnologia está em `TECHNOLOGY.md`; o de implementação (`IM` ↔ `CT`) **ainda não foi escrito**; ver "O que ainda não existe".
Método: `I` inspeção, `A` análise, `D` demonstração, `T` teste. Formato das linhas é lido por `check_requirements.py`.

## Necessidades e restrições (conceito)

| ID | Texto | Método | Aceitação | Satisfaz | Testes |
|---|---|---|---|---|---|
| SN-1 | Saber em que passo lógico e em qual campo de estado a execução do port (ZEEBO) deixa de coincidir com a do Dreamcast (DC) na demo de Speed Highway (Sonic, `K_SONIC.BIN`) | T | O relatório nomeia o passo (índice da amostra de pad), o campo e os dois valores em hexadecimal, para `K_SONIC.BIN` com SHA-256 registrado, e duas rodadas independentes de cada alvo concordam | — | AT-1, AT-2 |
| SN-2 | Dar o mesmo veredito para as outras cinco demos de pad gravado (Tails/Icecap, Knuckles/Mountain, Amy/Shelter, E102/Windy, Big/Beach) | T | Uma tabela de seis linhas com a primeira divergência (passo e campo) ou "sem divergência até a amostra final", uma por `K_*.BIN` | — | AT-4 |
| SN-3 | O veredito não pode depender de julgamento sobre vídeo | A | Um script reproduz o relatório a partir dos arquivos de traço e dos cabeçalhos, com saída idêntica byte a byte em duas execuções | — | AT-2 |
| SN-4 | O instrumento não pode alterar o comportamento que mede | T | O build normal (sem `SA1_TRACE`) mantém o hash `4ecbf924…`, e uma rodada com traço termina no mesmo estado final e com a mesma contagem de `rand` que uma sem traço | — | AT-5 |
| SN-5 | A referência é o comportamento do Dreamcast, não outro port | D | O build DC (GCC) no Flycast completa a gravação e, em 5 marcos, a captura coincide com a do binário original do varejo no mesmo marco | — | AT-3 |
| SN-6 | O resultado alimenta uma decisão: corrigir, aceitar ou documentar | I | O relatório final termina com uma das três decisões, a classe da causa e a ablação (uma variável alterada) que a sustenta | — | AT-6 |
| CON-1 | Dados proprietários e traços brutos ficam fora do git | I | `git status` e `git ls-files` ao fim não listam `K_*.BIN`, imagens de disco nem arquivos de traço; só scripts e relatórios | — | AT-6 |
| CON-2 | Trabalho na branch `demo-attract-tests`; sem push sem pedido | I | `git branch --show-current` dá `demo-attract-tests` e `git log @{u}..` não é enviado antes de pedido explícito | — | AT-6 |
| CON-3 | O ryzen usa no máximo o espaço livre acordado e nada é apagado sem autorização | I | `df` do ryzen antes e depois mostra ≥ 1 GB livres em `/mnt/200GB` e nenhum arquivo removido que não seja do próprio experimento | — | AT-3 |
| CON-4 | Um único dono do build no ideapad por vez | I | O `flock` de `build.sh` não é contornado; nenhum build concorrente aparece no log | — | AT-5 |
| CON-5 | O código de traço só existe sob `SA1_TRACE` | I | `grep -rn SA1_TRACE` mostra todo o código novo dentro de `#ifdef`, e o objeto de um build sem a macro não contém símbolos `trace_*` | — | AT-5 |
| CON-6 | A instalação do fullset, os saves e as configurações do usuário não são tocados | T | `verify_install.py --strict` dá rc 0 ao fim e os hashes de `udata/` e de `gfx.cfg` são os mesmos de antes | — | AT-5 |

## Requisitos lógicos

| ID | Texto | Método | Aceitação | Satisfaz | Testes |
|---|---|---|---|---|---|
| LF-1 | Fixar o estímulo: demo escolhida à força, SHA-256 do `K_*.BIN` verificado antes da rodada, estado de boot limpo | T | O cabeçalho do traço traz índice da demo, personagem, fase, ato, SHA-256 da gravação, commit e flags; duas rodadas do mesmo alvo têm cabeçalhos idênticos exceto a hora | SN-1, SN-3 | ST-1 |
| LF-2 | Amostrar um ponto por passo lógico, só enquanto `recording_mode == RECORDER_PLAY` | T | Na demo 1 o traço tem uma linha por amostra consumida (2.580 mais o marcador de fim) e nenhuma linha fora do modo PLAY | SN-1, SN-2 | ST-2 |
| LF-3 | Esquema único de campos para os três alvos | T | O mesmo analisador aceita as linhas de PC, DC e ZEEBO e reprova linha com campo ausente ou sobrando | SN-1, SN-3 | ST-6 |
| LF-4 | Emissão sem efeito colateral: sem chamar `rand`, `pad_scan` nem alocar no heap do jogo, e sem escrever em estado do jogo | T | Estado final e contagem de `rand` são iguais com e sem traço, no mesmo alvo | SN-4, CON-5 | ST-5 |
| LF-5 | Transporte por alvo com o mesmo formato textual | T | Em cada alvo o número de linhas recebidas é igual ao emitido, em sequência contínua, sem perda nem reordenação | SN-3 | ST-3 |
| LF-6 | Alinhar os alvos pelo índice da amostra, não por tempo nem por quadro | T | Traços de alvos com cadências diferentes (30 e 60 por segundo) casam 1:1 pelo índice; passo extra ou faltante é reportado com o índice | SN-1 | ST-4 |
| LF-7 | Diff bit a bit do primeiro campo divergente, com contexto de N passos | T | Um traço adulterado em 1 bit de um campo é apontado exatamente nesse passo e campo; sem adulteração o diff diz "idênticos" | SN-1, SN-3 | ST-4 |
| LF-8 | Sub-ganchos hierárquicos habilitados por nível, um por vez: S1 entrada→direção do stick, S2 integração de velocidade, S3 colisão e contato com o chão, S4 câmera | T | Ligar um nível adiciona só os campos desse nível e não altera os campos do nível base | SN-1 | ST-7 |
| LF-9 | Classificar a causa em numérica, sequência de RNG, ordem de tarefas/estado, cadência, dado de entrada, estado inicial ou PARCIAL/DESCONHECIDA | T | Para casos de controle conhecidos o procedimento devolve a classe certa; para divergência que não se encaixa devolve PARCIAL ou DESCONHECIDA, nunca uma classe forçada | SN-1, SN-6 | ST-7 |
| LF-10 | Rastrear o RNG por passo: contagem acumulada de chamadas a `rand`/`srand`, último valor e etiqueta do ponto de chamada | T | Um `rand` extra inserido de propósito em um passo muda a contagem nesse passo e o diff o aponta como primeira divergência | SN-1 | ST-7 |
| LF-11 | Controles de ablação que mudam uma variável por vez (distância de desenho, 16:9, 60 fps, `zfeat`, trigonometria rápida) | T | Cada controle muda só a variável nomeada (traço com o controle em cada posição difere só no que se espera) e o relatório de ablação cita o antes e o depois | SN-1, SN-6 | ST-7 |
| LF-12 | O alvo DC deve reproduzir a gravação e ser conferido contra o binário original | D | Em 5 marcos (amostras 300, 900, 1500, 2100 e 2580) a captura do DC (GCC) e a do original no Flycast mostram o mesmo trecho e a mesma pose; divergência visível reprova o DC como referência | SN-5 | ST-8 |
| LQ-1 | O traço não perturba o pacing nem o passo lógico | T | Rodada com traço e sem traço, no mesmo alvo, chegam ao mesmo estado final (mesmo hash do último passo e mesmo `rand`) | SN-4 | ST-5 |
| LQ-2 | Determinismo: duas rodadas do mesmo alvo dão o mesmo traço | T | Os dois traços são idênticos bit a bit; se não forem, a fonte do não determinismo é identificada antes de comparar alvos | SN-3 | ST-1 |
| LQ-3 | Completude: zero linhas perdidas | T | O contador de sequência é contínuo de 0 ao passo final, em todos os alvos | SN-1 | ST-2, ST-3 |
| LQ-4 | Tamanho e tempo: traço por demo e alvo com no máximo 2 MiB e diff em menos de 10 s | T | A demo 1 tem 2.581 linhas de até 800 B cada (≤ 2 MiB) e o diff de dois traços termina em menos de 10 s | SN-1 | ST-4 |
| LQ-5 | Rastreabilidade do experimento: o cabeçalho identifica build, alvo, gravação e emulador | I | O cabeçalho traz commit, flags, SHA-256 do `.mod`/ELF, alvo, SHA-256 do `K_*.BIN` e versão do emulador; um traço sem esses campos é inválido | SN-3 | ST-1 |

## Testes de aceitação

| ID | Descrição | Verifica | Portão |
|---|---|---|---|
| AT-1 | Traço completo da demo 1 nos três alvos, cada um com cabeçalho e sem buracos | SN-1 | G2, G3 |
| AT-2 | Relatório de primeira divergência ZEEBO×DC reproduzido por duas rodadas independentes e pelo script | SN-1, SN-3 | G4 |
| AT-3 | O DC no ryzen cumpre a demo e passa na conferência com o original, dentro do espaço de disco acordado | SN-5, CON-3 | G3 |
| AT-4 | Veredito das cinco demos restantes | SN-2 | G5 |
| AT-5 | Build normal inalterado; traço ligado e desligado terminam no mesmo estado; instalação e saves intactos; sem build concorrente | SN-4, CON-4, CON-5, CON-6 | G2 |
| AT-6 | Sintoma de Rafael (cai e faz outra rota) reproduzido no zeebx com captura ligada ao passo do traço; relatório final com decisão e ablação; repositório sem dados proprietários e na branch certa | SN-6, CON-1, CON-2 | G4, G5 |

## Testes de sistema

| ID | Descrição | Verifica | Portão |
|---|---|---|---|
| ST-1 | Duas rodadas do mesmo alvo: traços e cabeçalhos idênticos (exceto a hora) | LF-1, LQ-2, LQ-5 | G2 |
| ST-2 | Contagem de linhas igual às amostras consumidas, só em PLAY, sequência contínua | LF-2, LQ-3 | G2 |
| ST-3 | Cada transporte entrega todas as linhas, em ordem | LF-5, LQ-3 | G2, G3 |
| ST-4 | Diff com falha injetada (1 bit adulterado; 1 linha removida; cadências diferentes) e medida de tamanho e tempo | LF-6, LF-7, LQ-4 | G1 |
| ST-5 | Traço ligado e desligado: mesmo estado final e mesma contagem de `rand` | LF-4, LQ-1 | G2 |
| ST-6 | Paridade de esquema entre PC, DC e ZEEBO | LF-3 | G1 |
| ST-7 | Casos de controle de localização e classificação: amostra de pad alterada em 1 unidade; `rand` extra; cada controle de ablação | LF-8, LF-9, LF-10, LF-11 | G4 |
| ST-8 | Conferência do DC (GCC) contra o binário original por captura em 5 marcos | LF-12 | G3 |

## Suposições (cada uma com o portão que a decide)

| ID | Suposição | Portão | Se for falsa |
|---|---|---|---|
| A-1 | `pad_scan` consome uma amostra de pad por passo lógico durante a demo (há cinco chamadas em `stage.c`; qual vale no laço de ação não foi lido) | G1 | O índice de amostra deixa de ser o eixo de alinhamento; trocar por contador de passo próprio e reavaliar LF-6 |
| A-2 | Existe um ponto único, executado uma vez por passo lógico nos três alvos, depois da atualização das tarefas | G1 | Amostrar em outro ponto por alvo e provar a equivalência antes do diff |
| A-3 | O `K_SONIC.BIN` instalado é idêntico ao do disco original (procedência não verificada) | G0 | A causa pode estar no dado de entrada; o veredito é "dado diferente" e o resto do pacote para |
| A-4 | O Flycast é determinístico: duas rodadas dão o mesmo traço | G3 | Usar o Flycast só como referência estatística (vários traços) ou trocar de emulador |
| A-5 | O build GCC (`make dc`), que não é byte a byte o original, tem o mesmo comportamento dele | G3 | Instrumentar o build casado (SHC) ou usar só a conferência por captura |
| A-6 | PC, DC e ZEEBO usam o mesmo `rand` (`sdk/runtime/rand.c`, LCG de 32 bits efetivos) | G2 | A divergência de RNG vira causa certa, não hipótese |
| A-7 | A cadência de renderização (30 ou 60 por segundo, divisão de quadros) não altera a simulação | G2 | O alinhamento por amostra continua válido, mas a cadência vira variável de ablação |
| A-8 | Instrumentar não muda o tempo do passo a ponto de ativar o pacing ou pular passos | G2 | Emitir só um hash por passo e guardar o detalhe sob demanda |
| A-9 | O estado inicial do jogador ao começar a demo depende só de `progress_init` e `demo_set_flags`, não do save do usuário | G0 | Fixar o save no estímulo (LF-1) e repetir |
| A-10 | Forçar a demo 1 a partir do título reproduz o estado inicial da demo real do ciclo de atração (que vem depois de um evento e de um filme) | G2 | A divergência pode depender de estado herdado da demo anterior; rodar também a sequência natural e comparar os dois traços |
| A-11 | `zeebx run --serial=ARQUIVO` recebe todas as chamadas `DBGPRINTF` do `.mod`, sem o corte do resumo | G2 | Trocar por `zlog` em arquivo ou por um canal de memória lido ao fim |
| A-12 | O serial do SCIF a 1,5625 Mbaud não perturba o passo (espera < 4 ms por passo) e o Flycast o entrega sem perda | G3 | Descer o baud, enfileirar em RAM e drenar entre passos, ou usar o GDB do Flycast (E-15) |
| A-13 | O alias P4 `0xFFE8xxxx` e o bit de FIFO vazio de `SCFSR2` do manual valem no Flycast | G3 | Ajustar o acesso ao SCIF ao que o Flycast modela (E-15) |

## O que ainda não existe

| Nível | Conteúdo | O que o libera |
|---|---|---|
| Tecnologia (`TR` ↔ `IT`) | ganchos em C por alvo, formato de linha, transporte serial do DC, harness de host, scripts de coleta | G1 aprovado |
| Implementação (`IM` ↔ `CT`) | módulos `trace`, `trace_diff`, controles de ablação e seus testes de componente | tecnologia escrita |
