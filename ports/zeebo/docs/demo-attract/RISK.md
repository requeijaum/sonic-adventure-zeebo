# Riscos

Todo risco nomeia o portão em que ele se torna decidível. Um risco que nenhum portão decide seria bloqueador e vira linha explícita.

| ID | Risco | Probabilidade/impacto | Portão | Mitigação |
|---|---|---|---|---|
| R-1 | O traço perturba o passo (pacing, pulo de quadros) e fabrica divergência (A-8) | média/alta | G2 | ST-5 por alvo; emitir só um hash por passo se necessário |
| R-2 | A gravação ou o estado inicial diferem do original (A-3, A-9) | média/alta | G0 | verificação antes de qualquer gancho |
| R-3 | O Flycast não é determinístico (A-4) | baixa/alta | G3 | duas rodadas; várias rodadas e tratamento estatístico |
| R-4 | O serial do DC perde linhas | média/média | G3 | contador de sequência; sessão inválida (D-6); despejo de RAM como alternativa |
| R-5 | O build GCC do DC não se comporta como o original (A-5) | baixa/alta | G3 | conferência por captura em 5 marcos (LF-12); build casado se falhar |
| R-6 | Duas causas ao mesmo tempo mascaram a primeira | média/média | G4 | classe PARCIAL e ablação de uma variável |
| R-7 | Espaço insuficiente no ryzen (CON-3) | média/média | G3 | copiar só o necessário; pedir autorização antes de apagar qualquer coisa |
| R-8 | O código de traço vaza para o build normal (CON-5) | baixa/alta | G2 | `#ifdef SA1_TRACE` e conferência do hash `4ecbf924…` |
| R-9 | RNG ou cadência (A-6, A-7) invalidam o alinhamento pela amostra | baixa/alta | G2 | contagem de `rand` por passo e ablação de 30 e 60 por segundo |
| R-10 | O build `make dc` com `SA1_TRACE` desloca endereços e perde o casamento com `SHA256SUMS` | certa/baixa | G3 | aceitável: o comportamento não muda; a conferência é por captura, não por hash |
| R-11 | O sintoma é de apresentação ou câmera, não de simulação | baixa/média | G4 | campos de câmera no nível base; captura ligada ao passo |
| R-12 | O estado herdado da demo anterior no ciclo natural diferencia o traço forçado do traço real (A-10) | média/alta | G2 | rodar as duas formas no mesmo alvo e comparar |
| R-13 | O serial do DC atrasa o passo ou perde linhas por velocidade ou posição de bit errada (A-12, A-13) | média/média | G3 | medir o atraso por passo; escolher entre baud menor, fila em RAM ou GDB |
