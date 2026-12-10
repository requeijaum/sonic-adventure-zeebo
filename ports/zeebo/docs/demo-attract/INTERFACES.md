# Contratos de interface — traço de demo `SA1TRACE v1`

Este é o único canal que o projeto controla e por isso tem versão (`v1`). O analisador rejeita qualquer outra versão. Os contratos físicos de terceiros (SCIF do SH-4, serial do Flycast, `DBGPRINTF` do BREW) são descritos aqui só no que o projeto depende deles.

## Cabeçalho (uma chave por linha, começando com `#`)

```
#SA1TRACE v1
#target=ZEEBO            PC | DC | ZEEBO
#commit=<hex>            commit do repositório que gerou o build
#flags=<texto sem espaço>  ex.: SA1_TRACE_LEVEL=0,AUDIO=1
#image=<sha256|n/a>      SHA-256 do .mod, ELF ou binário do alvo
#emu=<nome-versão>       ex.: zeebx-0.6.0, flycast-4126f14, native
#demo=1                  índice de demo (TR-1)
#stage=4                 fase da demo (STAGE_HIGHWAY = 4)
#act=0
#char=0                  personagem (0 = Sonic)
#rec_size=30972          bytes da gravação lida (TR-2)
#rec_hash=<16 hex>       FNV-1a de 64 bits dos bytes da gravação
#level=0                 SA1_TRACE_LEVEL (TR-14)
#controls=<k=v,...>      controles de ablação ativos (TR-15)
```

Um traço sem qualquer uma dessas chaves é inválido (LQ-5).

## Linha de passo (nível base), em uma só linha

```
T seq=<dec> smp=<dec> on=<hex8> l=<hex2> r=<hex2> x=<dec> y=<dec>
  px=<hex8> py=<hex8> pz=<hex8> ax=<hex8> ay=<hex8> az=<hex8> vx=<hex8> vy=<hex8> vz=<hex8>
  md=<hex2> sm=<hex2> fl=<hex4>
  cx=<hex8> cy=<hex8> cz=<hex8> ca=<hex8> cb=<hex8> cc=<hex8>
  rn=<dec> rs=<dec> rl=<hex4> h=<hex8> | f=<dec> fs=<dec> ex=<0|1> rt=<hex8>
```

(quebras acima só para leitura: a linha real não tem quebra, campos separados por um espaço.)

- Antes de `|` ficam os **campos de simulação**: entram no diff e no hash. Depois de `|` ficam os **informativos** (`f` quadros exibidos, `fs` `frame_step`, `ex` passo extra por tempo, `rt` ponto de chamada do último `rand`): não entram no diff nem no hash, porque diferem entre alvos por construção (E-13, E-7).
- `seq` é contínuo de 0; `smp` é o índice da amostra de pad aplicada nesse passo. Na demo 1, `seq` e `smp` andam juntos de 0 a 2.579.
- Floats e ângulos são padrões de bits de 32 bits em hexadecimal, nunca decimais (D-3). `x` e `y` são os eixos de 16 bits com sinal da amostra.
- `md`, `sm`, `fl` são `mode`, `submode` e `flags` do jogador 0; `rn`, `rs`, `rl` são contagem de `rand`, contagem de `srand` e último valor.

### Hash `h`

FNV-1a de 32 bits (base `0x811C9DC5`, primo `0x01000193`). Para cada passo, alimenta-se, nesta ordem, os 4 bytes (little-endian) do `h` anterior (`0` no passo 0) e depois os bytes little-endian dos campos de simulação na ordem da linha, cada um com a largura do tipo: `smp` 4 B, `on` 4 B, `l` 1 B, `r` 1 B, `x` 2 B, `y` 2 B, os nove campos do jogador e os seis da câmera 4 B cada, `md` 1 B, `sm` 1 B, `fl` 2 B, `rn` 4 B, `rs` 4 B, `rl` 2 B. O analisador recalcula o hash e o compara (TR-6).

### Linha final

```
E seq=<dec> smp=<dec> h=<hex8>
```

Emitida uma vez, quando a gravação termina. Sem ela a sessão é `INVALIDA` (D-6).

### Linhas de nível

`S1` a `S4`, uma por passo e por nível ligado, começando com `seq=` (TR-14). Os campos de cada nível são definidos no nível de implementação, não entram em `h` nem no diff base. Os níveis 1 a 4 acrescentam linhas; as linhas `T` não mudam.

## Tamanho e orçamento

Linha `T` base: no máximo 400 B (TR-7). Demo 1: 2.581 linhas ≤ 1,1 MiB; com níveis, até 800 B por linha (LQ-4: ≤ 2 MiB por demo e alvo).

## Canais por alvo

| Alvo | Canal | Contrato de que o projeto depende | Número que decide |
|---|---|---|---|
| PC | arquivo em `SA1_TRACE_FILE` | o host escreve uma linha por chamada, sem reordenar | `seq` contínuo |
| ZEEBO | `DBGPRINTF` por linha, coletado por `zeebx run --serial=ARQUIVO` | o arquivo recebe todas as chamadas (A-11, ainda não verificado) | linhas recebidas = linhas emitidas |
| DC | escrita no SCIF a partir do build GCC; Flycast com `Debug.SerialConsoleEnabled=yes` grava os bytes na saída padrão (E-15) | `SCBRR2 = 0` dá 1,5625 Mbaud no modelo (`bauds = 200 MHz / 4 / (SCBRR2 + 1) / 32`), 10 bits por byte: ~156 KB/s | ≤ 4 ms de espera por passo (uma linha de 400 B ocupa ~2,6 ms) |

Registros do SCIF no modelo do Flycast (`sh4_mmr.h`, endereços físicos): `SCSMR2` `0x1FE80000`, `SCBRR2` `0x1FE80004`, `SCSCR2` `0x1FE80008`, `SCFTDR2` `0x1FE8000C`, `SCFSR2` `0x1FE80010`. O jogo no SH-4 os acessa pelo alias de P4 (`0xFFE8xxxx`) e espera o bit de FIFO vazio de `SCFSR2` antes de cada byte; o alias e a posição do bit vêm do manual do SH7750 e **não foram conferidos no Flycast**, então a primeira rodada do IT-5 os confere.

## Execução do lado DC

`flycast -config Debug:SerialConsoleEnabled=yes <disco>.gdi > traço.log`, sob um display virtual no ryzen; o coletor lê o arquivo até a linha `E` e encerra o Flycast com `TERM`. O Flycast não tem limite de tempo próprio, então o coletor impõe um prazo e marca a sessão `INVALIDA` se a linha `E` não chegar.
