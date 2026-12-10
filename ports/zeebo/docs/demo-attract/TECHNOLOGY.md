# Tecnologia — requisitos de tecnologia (TR) e testes de integração (IT)

Terceiro nível do modelo V: **tecnologia** (`TR`, como cada função lógica é realizada em cada alvo) ↔ **integração** (`IT`).
O nível de implementação (`IM` ↔ `CT`, módulos e testes de componente) segue depois da aprovação deste.
Formato das linhas igual ao de `REQUIREMENTS.md`; `check_requirements.py` lê os dois arquivos. Contratos de formato e de canal em `INTERFACES.md`.

## Requisitos de tecnologia

| ID | Texto | Método | Aceitação | Satisfaz | Testes |
|---|---|---|---|---|---|
| TR-1 | Forçar a demo N: com `SA1_TRACE_DEMO=N` (N ímpar, gravação de pad) o título entra em `TITLE_DEMO` no primeiro passo, com `demo_next = N`, e segue o caminho normal de `demo_advance()` (`title.c`, E-14) | T | Nos três alvos, com N=1, o jogo lê `K_SONIC.bin`, carrega Speed Highway ato 0 com Sonic e `recording_mode` fica `RECORDER_PLAY`; o cabeçalho do traço traz esse índice, fase, ato e personagem | LF-1 | IT-1 |
| TR-2 | Identificar a gravação carregada por tamanho e FNV-1a de 64 bits calculados no jogo sobre os bytes lidos, sem SHA-256 em guest; o analisador confere contra a tabela dos seis SHA-256 do G0 | T | O cabeçalho traz `rec_size=30972` e o `rec_hash` de `K_SONIC.bin`, e o analisador reprova (sessão inválida) qualquer par tamanho/hash fora da tabela | LF-1, LQ-5 | IT-1 |
| TR-3 | Chamar `trace_step()` no fim de `stage_run_step()` (E-13), sob `#ifdef SA1_TRACE`, só com `recording_on` e `recording_mode == RECORDER_PLAY` e `demo_event < 0` | T | Na demo 1 o traço tem uma linha `T` por amostra consumida e a linha final `E` na amostra do marcador; nenhuma linha aparece antes de `stage_reset_play` nem depois do fim | LF-2 | IT-2 |
| TR-4 | Ler os campos só por leitura: `player_get_task(0)->work` (`pos`, `ang`, `mode`, `submode`, `flags`), `speed` do `task_motion` e `camera_work`; cada float é copiado como inteiro de 32 bits por `memcpy`, sem nenhuma conta de ponto flutuante | I, T | Inspeção do código novo não mostra operação de float nem escrita em estado do jogo; o analisador relê cada campo hexadecimal para o mesmo padrão de bits que o jogo tinha | LF-3, LF-4 | IT-3, IT-7 |
| TR-5 | Contar o RNG dentro de `sdk/runtime/rand.c` e `srand.c` sob `SA1_TRACE`: `trace_rand_calls`, `trace_srand_calls`, `trace_rand_last` e `trace_rand_site` (`__builtin_return_address(0)`), sem alterar `_rnext` nem o valor devolvido | T | Num teste de host que chama `rand` N vezes a contagem é N e a sequência de valores é igual à do `rand` original; no jogo, um `rand` extra injetado no passo K muda a contagem exatamente em K | LF-10, LF-4 | IT-4 |
| TR-6 | Hash rolante de 32 bits (FNV-1a) sobre os bytes dos campos de simulação, em ordem fixa, só com aritmética inteira | T | O analisador recalcula o hash a partir dos campos de cada linha e ele coincide com o emitido em 100% das linhas dos três alvos | LF-3 | IT-3 |
| TR-7 | Formato de linha em ASCII, `chave=valor` separados por espaço, no esquema de `INTERFACES.md`; linha base com no máximo 400 B e com níveis até 800 B | T | A demo 1 gera 2.581 linhas de no máximo 400 B no nível base (≤ 1,1 MiB) e nenhuma linha passa de 800 B em qualquer nível | LF-3, LQ-4 | IT-3 |
| TR-8 | Transporte PC: o jogo nativo escreve as linhas no arquivo nomeado por `SA1_TRACE_FILE` (escolha de ambiente na camada do host, não no jogo) | T | O arquivo existe e tem tantas linhas quanto passos emitidos, com `seq` contínuo | LF-5 | IT-5 |
| TR-9 | Transporte ZEEBO: uma chamada `DBGPRINTF` por linha, coletada por `zeebx run --serial=ARQUIVO` | T | O arquivo de serial do zeebx contém todas as linhas, na ordem, sem o corte de ~1.000 notas do resumo final | LF-5 | IT-5 |
| TR-10 | Transporte DC: o build GCC escreve cada byte no SCIF (FIFO de transmissão, espera pelo bit `TDFE`) com `SCBRR2 = 0` (1,5625 Mbaud no modelo do Flycast), e o Flycast roda com `Debug.SerialConsoleEnabled=yes` e a saída padrão capturada em arquivo | T | O arquivo capturado tem todas as linhas, em sequência, e o tempo de espera acrescentado por passo medido no traço (`fs`/`ex`) é menor que o orçamento de 4 ms por passo | LF-5, LQ-1 | IT-5, IT-9 |
| TR-11 | Coletor e analisador `trace_parse.py` (Python, só biblioteca padrão): valida cabeçalho, esquema, hash rolante e sequência; marca a sessão `INVALIDA` ao primeiro defeito e nunca entrega sessão inválida ao diff | T | Entradas defeituosas (linha removida, hash adulterado, cabeçalho incompleto, `rec_hash` desconhecido) são rejeitadas com o número da linha; uma sessão íntegra é aceita | LF-5, LQ-3, LQ-5 | IT-3, IT-5 |
| TR-12 | Diff `trace_diff.py`: alinha por `smp`, compara só os campos de simulação, bit a bit, e imprime o primeiro campo divergente, os valores hexadecimais dos dois lados e N linhas de contexto, com saída determinística | T | Dois traços iguais dão "idênticos" com saída idêntica em duas execuções; um traço com 1 bit adulterado aponta o passo e o campo; passo faltante é apontado com o índice; a execução leva menos de 10 s | LF-6, LF-7, LQ-2, LQ-4 | IT-6 |
| TR-13 | Classificador `trace_classify.py`: aplica a tabela de hipóteses de `ARCHITECTURE.md` ao primeiro campo divergente e devolve a classe, ou `PARCIAL`/`DESCONHECIDA` quando mais de uma classe cabe ou nenhuma | T | Para os casos de controle (pad alterado, `rand` extra, flag inicial diferente) devolve entrada, RNG e estado inicial; para uma divergência sintética ambígua devolve `PARCIAL` | LF-9 | IT-6 |
| TR-14 | Níveis de sub-gancho por compilação: `SA1_TRACE_LEVEL` = 0 (base) a 4 (S1 a S4), um nível por build, cada nível acrescentando só campos próprios | T | Os traços dos níveis 0 a 4 têm campos de nível base idênticos entre si (mesmo hash base) e cada nível acrescenta só as colunas do seu grupo | LF-8 | IT-7 |
| TR-15 | Controles de ablação reutilizando o que já existe: no ZEEBO `gfx.cfg`/`zfeat`, `drawdist.cfg` e o 16:9/60 fps de `port_toggles`; no PC e no DC as opções equivalentes de `play` e os mesmos `port_toggles` | T | Mudar um controle muda só a variável nomeada: dois traços do mesmo alvo que diferem em um controle mostram o resultado no relatório de ablação, e os demais controles ficam registrados iguais no cabeçalho | LF-11 | IT-8 |
| TR-16 | Referência do DC: o build `make dc` roda no Flycast do ryzen e é conferido contra o binário original pela mesma gravação, por captura nos marcos ou, se a captura não funcionar, por leitura de memória nos marcos pelo servidor GDB do Flycast (E-15) | D | Nos marcos 300, 900, 1500, 2100 e 2580 a pose do jogador (captura ou leitura de memória) do build GCC e do original coincide dentro da tolerância definida no `runs.log` do G3, ou o DC é reprovado como referência | LF-12 | IT-9 |
| TR-17 | Isolamento do build normal: todo código novo dentro de `#ifdef SA1_TRACE`; os objetos de um build sem a macro não têm símbolos `trace_` | I, T | `nm` sobre o `.mod`/ELF/PC sem `SA1_TRACE` não lista símbolo `trace_*`, e o build normal do port mantém o hash `4ecbf924…` | LF-4, LQ-1 | IT-7 |

## Testes de integração

| ID | Descrição | Verifica | Portão |
|---|---|---|---|
| IT-1 | Estímulo forçado e cabeçalho: cada alvo carrega a gravação certa, e o cabeçalho com `rec_size`/`rec_hash` bate com a tabela do G0 | TR-1, TR-2 | G2, G3 |
| IT-2 | Amostragem: contagem de linhas igual às amostras da gravação (demo 1, PC e ZEEBO) | TR-3 | G2 |
| IT-3 | Paridade e integridade: linhas dos três alvos passam no mesmo analisador; floats relidos têm os mesmos bits; hash recalculado igual ao emitido | TR-4, TR-6, TR-7, TR-11 | G1, G2 |
| IT-4 | RNG: contagem exata, valor igual ao `rand` original e `rand` injetado visto no passo certo | TR-5 | G2 |
| IT-5 | Transporte e coleta em PC, ZEEBO e DC: linhas completas e em ordem; defeitos injetados são rejeitados pelo analisador | TR-8, TR-9, TR-10, TR-11 | G2, G3 |
| IT-6 | Diff e classificação de ponta a ponta: pad alterado em 1 unidade no passo K, `rand` extra no passo K e flag inicial diferente são localizados e classificados | TR-12, TR-13 | G4 |
| IT-7 | Níveis e isolamento: níveis 0 a 4 com a mesma base; build normal sem símbolos `trace_` e com hash `4ecbf924…`; inspeção do código novo | TR-4, TR-14, TR-17 | G2 |
| IT-8 | Controles de ablação: cada controle muda só a variável nomeada | TR-15 | G4 |
| IT-9 | Referência do DC: sobrecusto do serial dentro do orçamento e conferência contra o original nos 5 marcos | TR-10, TR-16 | G3 |

## Opções de tecnologia (com a rejeitada)

| Decisão | Escolha | Rejeitada e por quê |
|---|---|---|
| Hash da gravação no jogo | FNV-1a de 64 bits | SHA-256 em guest: ~100 linhas de código no jogo para o que o analisador confere por tabela |
| Formato do traço | texto ASCII | binário: menor, mas ilegível em log serial e impossível de inspecionar no terminal |
| Serial do DC | SCIF direto, 1,5625 Mbaud | 115.200 baud: 774 KB levariam ~67 s de tempo de guest e mudariam o ritmo da demo |
| Leitura de float | cópia dos bits | impressão decimal: perde bits e esconde divergência de 1 ulp |
| Referência original | GDB do Flycast, só se a captura falhar | instrumentar o binário original: não há como compilar nele (E-11) |

## O que ainda não existe

| Item | O que o libera |
|---|---|
| Caminho de acesso a `speed` (`task_motion`) e aos campos `action`/`status` do jogador | leitura do código no nível de implementação (IM) |
| Formato exato da tolerância do TR-16 | resultado do G3 |
| Confirmação de que `--serial=ARQUIVO` do zeebx recebe todos os `DBGPRINTF` | IT-5 no G2 (A-11) |
| Confirmação de que o `rand` do PC nativo é o de `sdk/runtime/rand.c` | G2 (A-6) |
| Módulos (`IM`) e testes de componente (`CT`) | aprovação deste nível |
