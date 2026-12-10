# Roteiro

Fases mapeadas aos portões; esforço em sessões de bancada. Sem datas: cada portão só abre quando o anterior fecha.

| Fase | Portão | Entrega | Esforço | Condição de encerramento |
|---|---|---|---|---|
| P0 Estímulo (**feito em 08/12**, ver `runs.log`) | G0 | SHA-256 dos seis `K_*.BIN` contra o disco; leitura de `progress_init` e do save | 0,5 | gravação diferente: relatório e parada |
| P1 Modelo e harness | G1 | analisador, diff e traços sintéticos com testes e mutações | 1 | sem ponto único de amostragem: redesenhar D-2 |
| P2 PC e ZEEBO | G2 | ganchos sob `SA1_TRACE` em PC e ZEEBO; traços da demo 1; `runs.log` | 1,5 | não determinismo inexplicado: tratar como achado |
| P3 DC no ryzen | G3 | `make dc` com traço, Flycast com serial, conferência com o original | 1,5 | DC não reproduz o original: captura apenas ou build casado |
| P4 Causa | G4 | primeira divergência, localização S1–S4, classe e ablação | 1 | não localizável: relatório negativo |
| P5 Demais demos | G5 | tabela das seis demos e decisão | 1 | causa não generaliza: casos separados |

Total estimado: 6,5 sessões. O nível de tecnologia (`TR` ↔ `IT`) foi escrito em 08/12/2026 (`TECHNOLOGY.md`, `INTERFACES.md`); o de implementação (`IM` ↔ `CT`) vem depois da aprovação.
