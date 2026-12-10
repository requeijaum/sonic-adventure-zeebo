# Arquitetura lógica

Só o nível lógico: funções, dados e decisões. Nenhuma linguagem, nenhum endereço de memória nem formato de arquivo é fixado aqui (isso é tecnologia).
Citações `E-n` apontam para `annex/EVIDENCE.md`; `D-n` para as decisões deste arquivo.

## Decomposição funcional

| Função | Responsabilidade (uma linha) | Não deve |
|---|---|---|
| F1 Estímulo | Escolher a demo, verificar a gravação e fixar o estado de boot | Depender de save, `gfx.cfg` ou tecla do usuário |
| F2 Amostragem | Capturar o estado de simulação em um ponto fixo de cada passo lógico, só em PLAY | Chamar `rand`, `pad_scan`, alocar no heap do jogo ou escrever em estado do jogo |
| F3 Emissão | Converter a amostra em linha canônica e entregá-la ao transporte do alvo | Formatar de modo diferente por alvo nem bloquear o passo (D-4) |
| F4 Coleta | Receber as linhas, conferir a sequência e gravar o traço com cabeçalho | Descartar ou reordenar linha em silêncio |
| F5 Alinhamento e diff | Alinhar traços pelo índice da amostra e achar o primeiro campo divergente (bit a bit) | Usar tolerância numérica no diff principal (D-3) |
| F6 Localização | Habilitar sub-ganchos de um nível por vez e repetir F5 | Ligar mais de um nível por rodada |
| F7 Classificação | Mapear o primeiro campo divergente para uma classe de causa | Devolver classe forçada quando a evidência é parcial |
| F8 Ablação | Mudar uma variável por vez e reexecutar | Mudar duas variáveis na mesma rodada |

Fluxo e sequência de uma rodada: F1 → (alvo executa a demo; F2 amostra cada passo; F3 emite; F4 coleta) → F5 → (se há divergência) F6 → F7 → F8 → relatório.

## Estados de uma sessão de traço

`OCIOSA` → `ARMADA` (demo escolhida, gravação verificada) → `AMOSTRANDO` (modo PLAY, uma linha por passo) → `FECHADA` (marcador de fim da gravação) → `COLETADA` (sequência completa) | `INVALIDA` (linha perdida, cabeçalho incompleto ou fora de PLAY).
Só `COLETADA` entra no diff. `INVALIDA` nunca é comparada (D-6).

## Esquema lógico da linha de traço

Um cabeçalho por sessão (LQ-5) e uma linha por passo. Campos por linha, nível base:

| Grupo | Campos |
|---|---|
| Índice | `seq` (contador contínuo), `sample` (índice da amostra de pad consumida) |
| Entrada | `on`, `l`, `r`, `x1`, `y1` (a amostra aplicada ao pad 0) |
| Jogador 0 | posição x, y, z; ângulo x, y, z; velocidade x, y, z; ação; status; flags (floats como padrão de bits em hexadecimal) |
| Câmera | posição x, y, z; ângulo x, y, z |
| RNG | contagem acumulada de `rand`, contagem de `srand`, último valor, etiqueta do último ponto de chamada |
| Hash | hash rolante de 32 bits sobre todos os campos acima, do passo 0 ao atual |
| Cadência (informativo, fora do diff) | `frame` (quadros exibidos), `frame_step` e `extra` (passo extra por tempo, E-13), para o F7 distinguir cadência de simulação |

Níveis adicionais (LF-8), só quando ligados: S1 ângulo do stick e rumo calculados; S2 parcelas da integração de velocidade; S3 resultado de colisão e normal do chão; S4 alvo e distância da câmera.

## Hipóteses de causa e o que cada uma prevê (alimenta F7)

| Classe | Primeiro campo a divergir | Por que (evidência) |
|---|---|---|
| Dado de entrada | `on`/`l`/`r`/`x1`/`y1` já no primeiro passo | `K_*.BIN` diferente ou lido com tamanho errado (E-6). **Descartada para os seis arquivos do disco JP no G0 (E-12);** resta a leitura no alvo, que o traço confere
| Estado inicial | posição ou flags no passo 0 | `progress_init`, `demo_set_flags` e o save (E-5, A-9) |
| Sequência de RNG | contagem de `rand` antes de qualquer posição | a repetição só segue a gravação se as chamadas a `rand` forem as mesmas; `pace.c` já avisa que passos que sorteiam só o que está em vista mudam com a janela (E-3, E-7) |
| Numérica | posição ou velocidade, com `rand` igual | float do ARM mole, trigonometria rápida e `FSCA`/`FSRRA` do SH-4; diferença de 1 unidade de ângulo em 148 de 64.911 posições de stick já medida entre implementações (E-8) |
| Ordem de tarefas/estado | flags/ação antes da posição, ou `rand` com mesma contagem e etiqueta diferente | podas sob `!demo_playing` e `zlive` (E-9) |
| Cadência | `seq` e `sample` deixam de andar juntos | 30 e 60 por segundo, divisão de quadros (E-7) |

A tabela é conjectura até o G4: o diff decide qual linha vale. Se mais de uma linha cabe, a classe é PARCIAL e F8 separa.

## Decisões

### D-1 Comparar pelo índice da amostra de pad
O eixo comum é o índice da amostra, porque é o que a gravação define e é igual nos três alvos. Rejeitado: tempo de parede e número de quadro, porque 30 e 60 por segundo e a divisão de quadros (E-7) os desalinham.

### D-2 Um ponto de amostragem por passo lógico, no fim de `stage_run_step`
O ponto é o fim de `stage_run_step()` (E-13), executado uma vez por passo, com o `pad_scan` do mesmo passo já aplicado. Rejeitado: dentro de `pad_scan`, que tem 17 chamadores e roda também no título e em menus (E-2); e no fim do render (`host_serve_request`, E-10), cuja cadência muda com a divisão de quadros.

### D-3 Comparação bit a bit
O diff principal compara os padrões de bits dos floats com tolerância zero. Rejeitado: comparar com épsilon, que esconde justamente o início de uma divergência que a dinâmica depois amplifica. O tamanho do erro em ulps é só relatório secundário.

### D-4 Transporte do DC pelo serial (SCIF) até o log do Flycast
O Flycast escreve os bytes do SCIF na saída padrão com `Debug.SerialConsoleEnabled` (E-15); a velocidade se escolhe com `SCBRR2`. Rejeitado: `host_save_file`, que exige um host de desenvolvimento e espera um vsync por pedido (E-10), e o despejo da RAM por estado salvo, que fica como alternativa se o serial perder linhas (R-4).

### D-5 Rastrear o RNG por contagem e etiqueta, não pelo estado interno
O `rand` é o mesmo código nos três alvos (E-7), então contagem, último valor e ponto de chamada bastam e não dependem da implementação. Rejeitado: ler `_rnext` diretamente, que já está implícito no último valor.

### D-6 Sessão inválida nunca é comparada
Uma linha perdida produz divergência falsa. Rejeitado: tolerar buracos e "interpolar", que transforma falha de coleta em achado.

### D-7 DC é o build GCC, conferido por captura contra o original
O build casado (SHC) é o único byte a byte igual ao original (E-11) mas não é instrumentável sem perder o casamento; o GCC é instrumentável e roda no Flycast. A equivalência é suposição A-5 e é conferida em 5 marcos (LF-12). Rejeitado: tratar o GCC como o original sem conferência.

### D-8 Ordem dos portões pela informação por custo
G0 (a gravação e o estado inicial coincidem?) vem antes de qualquer gancho, porque pode encerrar tudo por menos de uma hora. O DC (G3, o mais caro) vem depois de provar o instrumento em PC e ZEEBO (G2).

## Domínios de falha

| Domínio | Falha | Efeito | Contenção |
|---|---|---|---|
| Estímulo | gravação ou estado inicial diferente | veredito "dado/estado" | G0 antes de tudo |
| Instrumento | traço perturba o passo | divergência fabricada | ST-5 por alvo |
| Transporte | linha perdida | sessão inválida | contador de sequência, D-6 |
| Referência | DC não reproduz o original | comparação sem valor | LF-12, kill do G3 |
| Análise | duas causas misturadas | classe errada | PARCIAL e F8 |
