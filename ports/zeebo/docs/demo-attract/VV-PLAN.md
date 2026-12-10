# Plano de V&V — portões G0 a G5

Ordem por informação por custo: o negativo decisivo mais barato vem primeiro. Cada portão tem entrada, saída e **critério de encerramento (kill)** escrito antes do trabalho.
Canais de observação por rodada: (1) traço do alvo, (2) log serial ou `zlog`, (3) captura de tela final, (4) manifesto do build (commit, flags, SHA-256), (5) estado do git. **Uma rodada sem os cinco é inválida**, não apenas mais fraca.

Registro de rodada (`runs.log`, uma linha por rodada, comparável entre alvos):
`portão | teste | data-hora | alvo | build (commit+flags+SHA) | SHA-256 da gravação | resultado (PASS, FAIL, PARTIAL) | observação`.
Nunca se escreve PASS para teste que não rodou.

## G0 — Estímulo e estado inicial

- **Decide:** A-3 e A-9. A gravação instalada é a do disco? O estado inicial da demo independe do save do usuário?
- **Entrada:** nenhuma; só leitura do código e do disco original, mais uma rodada no zeebx sem instrumento.
- **Saída:** SHA-256 de `K_SONIC.BIN` do disco original igual ao instalado (e dos outros cinco); leitura de `progress_init` e `demo_set_flags` mostrando que o save não entra, ou fixação do save em LF-1.
- **Kill:** se um `K_*.BIN` instalado difere do original, o veredito é "dado de entrada" e o pacote para aqui com um relatório de uma página.
- **Custo:** meia sessão.
- **Resultado (08/12/2026):** A-3 decidida: os seis `K_*.BIN` do disco JP são idênticos aos da instalação e aos da eNAND (E-12); a classe "dado de entrada" sai da lista. A-9 **parcial**: `progress_init` zera as flags de história e os recordes; as opções do port (`gfx.cfg`, `zfeat`) não são zeradas e entram como variáveis de ablação (LF-11). O G0 está aprovado; o kill não disparou.

## G1 — Modelo lógico e harness de host

- **Decide:** A-1 e A-2; ST-4 e ST-6.
- **Entrada:** G0 aprovado; esquema de `ARCHITECTURE.md` revisado.
- **Saída:** analisador e diff funcionando no host contra traços sintéticos; ST-4 (adulterar 1 bit, remover 1 linha, cadências diferentes) e ST-6 verdes; mutações plantadas no diff reprovam por falha de teste nomeada; leitura do laço de ação mostrando qual `pad_scan` e qual ponto de amostragem valem.
- **Kill:** se não há um ponto único por passo lógico nos três alvos (A-2 falsa), redesenhar D-2 antes de qualquer gancho.
- **Custo:** 1 sessão.
- **Resultado parcial (08/12/2026, leitura de código):** A-1 e A-2 decididas em E-13: `stage_run_step()` chama `pad_scan()` uma vez por passo e termina em um ponto único, a amostragem fica no fim dele; o número de passos por quadro depende do relógio (passo extra por `timer_elapsed()`), por isso o eixo é o passo, não o quadro. Faltam ST-4 e ST-6, que exigem o harness.

## G2 — PC e ZEEBO

- **Decide:** A-6, A-7, A-8; ST-1, ST-2, ST-3 (PC e ZEEBO) e ST-5; AT-5.
- **Entrada:** G1 aprovado; um dono do build no ideapad.
- **Saída:** traços de PC e ZEEBO da demo 1, completos, idênticos em duas rodadas; traço ligado e desligado terminam no mesmo estado; build normal com hash `4ecbf924…`; `verify_install --strict` rc 0.
- **Kill:** não determinismo de um alvo que não se explica em 2 sessões: parar as comparações e tratar o não determinismo como o achado.
- **Custo:** 1,5 sessão.

## G3 — DC no ryzen

- **Decide:** A-4 e A-5; ST-3 (DC), ST-8; AT-3; completa AT-1.
- **Entrada:** G2 aprovado; ≥ 1 GB livres em `/mnt/200GB` depois de copiar só o necessário do `orig/` (sem apagar nada que não seja do experimento, CON-3); `make dc` sem instrumento compila no ryzen.
- **Saída:** traço do DC completo da demo 1 pelo serial do Flycast, sem perda; duas rodadas idênticas; capturas do DC e do original iguais nos marcos 300, 900, 1500, 2100 e 2580.
- **Kill:** se o DC (GCC) não reproduz o original nos marcos (A-5 falsa), passar à conferência por captura apenas ou ao build casado; se o serial perde linhas e o despejo de RAM também falha em 2 sessões, reduzir o traço a um hash por passo.
- **Custo:** 1,5 sessão.

## G4 — Primeira divergência e causa

- **Decide:** ST-7; AT-2; AT-6.
- **Entrada:** G2 e G3 aprovados.
- **Saída:** relatório com passo, campo, valores em hexadecimal nos dois alvos e classe da causa; divergência localizada pelos níveis S1 a S4 (um por vez); ablação de uma variável que a faz sumir ou se mover; a queda do personagem no zeebx ligada ao passo do traço.
- **Kill:** se a divergência não for localizável até S4, entregar o relatório negativo de uma página (o que foi medido, qual suposição falhou, o que a tornaria viável).
- **Custo:** 1 sessão.

## G5 — Demais demos e decisão

- **Decide:** AT-4 e SN-6.
- **Entrada:** G4 aprovado.
- **Saída:** tabela das seis demos (primeira divergência ou "sem divergência até o fim"); decisão final (corrigir, aceitar ou documentar) com a evidência.
- **Kill:** se a causa da demo 1 não generaliza, registrar cada demo como caso separado em vez de forçar uma explicação única.
- **Custo:** 1 sessão.
