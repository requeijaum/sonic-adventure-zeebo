# Casos de legenda para reproduzir no jogo

Gerado em 04/12/2026 a partir de `build/zeebo/ptbr.ztx` (3.040 entradas) com `ports/zeebo/tools/audit_ptbr_lines.py --where`. As contagens de linhas e pixels são **estimativas por métrica de fonte**, não capturas em jogo; a coluna "onde" aponta o banco de mensagens de campo (`build/zeebo/*_mes_*.bin`): arquivo, índice da pessoa (NPC), ramo e item. O modelo da janela (512×64, passo de 28 px: duas linhas inteiras, a terceira com 8 de 24 px, a quarta em diante fora) está em `ports/zeebo/tests/legend_window_test.py`.

Quem for reproduzir: o prefixo do banco sugere a área (`ss` provavelmente Station Square, `mr` Mystic Ruins, `past` Past); o significado das letras do sufixo (`a`, `b`, `e`, `k`, `l`, `m`, `s`) **não foi decodificado**, então é preciso identificar a cena no jogo. Conversar com `lang=pt` e capturar em resolução cheia, registrando a build (`.build_manifest`) e o hash. Quando um caso for confirmado ou refutado, anotar aqui.

| Caso | Hash | Linhas | Maior linha (px) | Onde | Texto (PT-BR) |
|---|---|---|---|---|---|
| 2 linhas (controle: cabe na janela atual) | `4cfddf48b8763dd9` | 2 | 400 | ss_mes_m.bin pessoa 22 ramo 3 item 1 | Em algum lugar por aí existe / um homem chamado Dr. Eggman. |
| 2 linhas (controle: cabe na janela atual) | `e39d4c997cb50eb9` | 2 | 400 | ss_mes_b.bin pessoa 6 ramo 2 item 1 | Mas também não quero / me mudar pra perto do trabalho. |
| 3 linhas (3a linha cortada em 8/24 px) | `558022d7eea25d85` | 3 | 497 | mr_mes_a.bin pessoa 12 ramo 5 item 1 | Se eu encontrar uma máquina / dessas... / Devo fingir que estou morto, ou o quê? |
| 3 linhas (3a linha cortada em 8/24 px) | `68db9b60de3faa5c` | 3 | 443 | ss_mes_l.bin pessoa 2 ramo 0 item 2 | Mas agora tenho um novo problema. / Só quero sorrir para ele,  / mas agora tenho que |
| 3 linhas (3a linha cortada em 8/24 px) | `5ce364067c64f293` | 3 | 415 | ss_mes_a.bin pessoa 0 ramo 0 item 3 | Se segurar mais tempo, você pula / mais alto e mais longe! / Você sabia? |
| 4 linhas (4a linha fora) | `9d19f47b4e22c308` | 4 | 437 | ss_mes_s.bin pessoa 2 ramo 0 item 2 | tão nervosos que nem / conseguem comprar um hambúrguer. / E ela está assim / desde ontem. |
| 4 linhas (4a linha fora) | `1b84f2bc62c8d3e6` | 4 | 405 | mr_mes_a.bin pessoa 1 ramo 0 item 2 | Eles querem que eu pare com  / essas bobagens e volte pra casa. / Os pais nunca entendem.  / Eu vou fazer o qu |
| 4 linhas (4a linha fora) | `c654d2a7ff56ad11` | 4 | 390 | ss_mes_k.bin pessoa 2 ramo 3 item 2 | Sinto como se alguém estivesse / de olho pra aprontar algo. / Não posso baixar a guarda, / nem por um segundo. |
| 5 linhas | `2c06f0141b881554` | 5 | 370 | ss_mes_a.bin pessoa 9 ramo 1 item 1 | meus pés me trazem / automaticamente pra cá. / A culpa não é minha, / é como se meus pés tivessem / vida própr |
| 5 linhas | `dd6e4b53e86957a2` | 5 | 298 | mr_mes_a.bin pessoa 7 ramo 0 item 2 | Não acredito que uma  / garota tão linda quanto  / você / estaria num lugar  / como esse. |
| 6 linhas | `2f2101e181016aca` | 6 | 263 | ss_mes_a.bin pessoa 38 ramo 1 item 1 | nunca se sabe quando / ele vai voltar. / Ele deve estar nas / Ruínas Místicas / procurando relíquias / antigas |
| 1 linha mais larga que 512 px | `142f36d5bc3bf5b6` | 1 | 634 | mr_mes_e.bin pessoa 0 ramo 1 item 1 | Parece que houve um desmoronamento. Que medo~. |

Resultado em jogo: **não verificado** (nenhum caso foi reproduzido ainda).
