# Instrumentação das demos attract — pacote de projeto (modelo V, níveis de conceito e lógica)

Branch: `demo-attract-tests`. Estado: **conceito, lógica e tecnologia modelados; implementação (`IM` ↔ `CT`) ainda não escrita; G0 aprovado** (ver `STATUS.md` e `runs.log`).
Idioma: PT-BR, como o resto de `ports/zeebo/docs/`.

## Pergunta que o pacote precisa decidir

Na demo attract de Speed Highway (Sonic, pads gravados em `K_SONIC.BIN`) o personagem cai e faz outra rota no Zeebo: o jogo não faz o que foi gravado.
**Em que passo lógico e em qual campo de estado a execução do port deixa de coincidir com a do Dreamcast, e qual é a causa?**
Qualquer resposta tem de sair de dados comparáveis entre alvos, não de vídeo.

## ConOps

**Operador:** Rafael decide e confirma o sintoma; o agente escreve o gancho, o coletor e o diff; o ryzen executa o lado Dreamcast.
**Instrumento:** um traço por passo lógico da simulação, com o mesmo esquema em três alvos, mais uma ferramenta que acha a primeira divergência.
Os alvos (ver `annex/EVIDENCE.md`, E-1 a E-4):

| Alvo | O que é | Onde roda | Papel |
|---|---|---|---|
| PC | decomp nativo (`make pc`, `play --headless`) | ideapad | alvo barato; controle intermediário |
| ZEEBO | o port (`make zeebo` → `sa1g.mod`) | zeebx no ideapad | alvo investigado |
| DC | `make dc`, build GCC (SH-4 GCC 16.2.0 + SH4ZAM) | Flycast no ryzen | **referência** do comportamento Dreamcast |

**Perfil da missão (passos numerados):**
1. Fixar o estímulo: demo escolhida à força, bytes de `K_*.BIN` verificados por SHA-256, estado de boot limpo (sem save nem `gfx.cfg` do usuário).
2. Compilar cada alvo com `SA1_TRACE`; o build normal não muda (hash `4ecbf924…`).
3. Rodar a demo do início ao marcador de fim, coletando o traço (arquivo no PC, serial no DC, serial/`zlog` no Zeebo).
4. Normalizar e alinhar os traços pelo índice da amostra de pad (não por tempo nem por quadro).
5. Achar a primeira divergência bit a bit e mostrar o contexto.
6. Localizar com sub-ganchos, uma variável por vez (passo → função → operação).
7. Classificar a causa e provar por ablação (mudar uma variável faz a divergência sumir ou se mover).
8. Repetir nas outras cinco demos de pad gravado e registrar o veredito.

**Ambiente:** ideapad (16 núcleos, SSD com `build/`, zeebx) e ryzen (8 núcleos, ocioso, ~4,3 GB livres em `/mnt/200GB`, SH-4 GCC 16.2.0 e Flycast já compilados).
**Orçamento:** ~6 sessões de bancada (ver `ROADMAP.md`); o G0 custa uma fração de uma sessão e pode encerrar a investigação.

```
 K_*.BIN (SHA-256) ──► [F1 estímulo] ──┬──► PC     ──┐
 boot limpo, demo fixa                  ├──► ZEEBO  ──┼─► [F3/F4 emissão e coleta] ─► traço por alvo
                                        └──► DC(ryzen)┘                                   │
                                  [F2 amostragem no passo lógico] ◄── mesmo gancho        ▼
                                                                         [F5 diff] ─► [F6 localização] ─► [F7 classificação]
                                                                                                │
                                                                       ablação (F8) ◄───────────┘ veredito + decisão
```

**Fora de escopo (com o motivo):**
- Corrigir a divergência: o pacote decide a causa; a correção é outro trabalho e só começa depois do G4.
- Medir desempenho (fps): não faz parte da pergunta; o traço é por passo lógico, não por quadro.
- Instrumentar o binário original do varejo: não há como compilar nele; ele entra só como conferência por captura (G3).
- Zeebo físico: sem canal de observação de estado no aparelho; só zeebx.
- Demos com evento (seis demos de evento script): não dependem de pad gravado; ficam para depois, se o veredito pedir.

## Documentos

`REQUIREMENTS.md` (necessidades, restrições, requisitos lógicos, testes, suposições) · `TECHNOLOGY.md` (requisitos de tecnologia e testes de integração) · `INTERFACES.md` (formato do traço e canais) · `TRACE.md` (matriz gerada) · `ARCHITECTURE.md` (decomposição lógica, esquema do traço, decisões) ·
`VV-PLAN.md` (portões G0–G5) · `RISK.md` · `ROADMAP.md` · `STATUS.md` · `annex/EVIDENCE.md` (fatos das fontes primárias e o que **não** foi achado) · `check_requirements.py` (auditoria mecânica).
