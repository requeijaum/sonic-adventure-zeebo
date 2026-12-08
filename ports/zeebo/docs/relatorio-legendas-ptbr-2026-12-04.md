# Diagnóstico — legendas e diálogos PT-BR cortados

Data: 04/12/2026, madrugada, fuso -03. Escopo: inspeção das capturas e miniaturas locais, leitura do código, análise do corpus e prova isolada da rotina de bitmap. **Nenhuma correção foi implementada** (atualização de 08/12: o remendo da janela de 4 linhas entrou em `gen_patch.py`, ainda sem build nem teste; ver roadmap, seção 7.B; reflow por pixel e paginação seguem pendentes). O problema foi relatado por Rafael: frases parecem perder linhas; proposta desejada é até quatro linhas, mais largura, sem reduzir a fonte.

## 1. Resultado

**Causa de truncamento vertical confirmada no código e em teste isolado:** a janela de mensagem tem altura lógica de 52 px e textura de 512×64 px; a fonte é 24 px e o passo entre linhas é 28 px. A terceira linha começa em y=56 e apenas suas primeiras 8 linhas de pixels cabem na textura; a quarta começa em y=84 e não é desenhada. Já existem textos traduzidos de três a seis linhas em bancos de mensagens de campo.

**Limite da evidência visual:** nas capturas disponíveis desta sessão, as duas legendas de jogo legíveis não demonstram uma terceira linha sendo cortada. Elas permitem identificar uma fonte e um problema separado de glifo. A reprodução real de um dos balões longos ainda é necessária para vincular uma captura concreta a uma entrada e confirmar a correção fim a fim. Não confundir a evidência estática e o harness com um teste no jogo.

**Escopo da proposta:** quatro linhas ajudam bastante, mas o levantamento encontrou entradas com cinco e seis linhas; é necessário reflow e, quando não couber, paginação sem perder texto. A mudança deve preservar o tamanho da fonte.

## 2. Capturas examinadas

A consulta ocorreu depois da meia-noite. Para não perder a sessão que o usuário chamou de “hoje”, foram examinadas **todas as 11 capturas PNG de 03/12** em `~/.config/zeebx/screenshots/Sonic Adventure 1 (Zeebo eNAND)/` e **12 miniaturas de save state** gravadas entre 03/12 e 04/12 em `~/.config/zeebx/states/`. As miniaturas são arquivos `.rgb565` separados, 160×120, não imagens de resolução completa embutidas nos estados. Não foi carregado nem alterado nenhum save state.

| Captura PNG, 03/12 | O que aparece | Evidência para legenda |
|---|---|---|
| 19:18:52 | seleção de cartão | sem diálogo |
| 19:19:00 | seleção de arquivo | sem diálogo |
| 19:19:08 | menu principal | sem diálogo |
| 19:29:22 | Sonic na área da piscina | uma linha: `Metido? Fui intrometido?`; completa na imagem |
| 19:31:43 | interior de Station Square | sem diálogo legível |
| 19:33:38 | área externa | sem diálogo |
| 19:39:58 | resultado de chefe | sem diálogo |
| 19:43:13 | cena de evento | sem diálogo visível |
| 19:56:53 | Windy Valley | sem diálogo |
| 20:15:29 | Windy Valley, dica | duas linhas visíveis; o ordinal após `n` aparece como bloco ruidoso |
| 23:43:31 | logo SEGA | sem diálogo |

A dica de 20:15:29 corresponde ao texto presente em `ports/zeebo/tools/gen_ptbr.py:627-630`: `Nos painéis após o nº 1, pule logo\nao tocar neles para não cair!`. Ela aparece em duas linhas e o trecho visível é compatível com o texto; a imagem, sozinha, não prova uma linha omitida. O caractere `º` defeituoso é uma questão independente: o commit `1a13522`, de 04/12 00:03, acrescentou seu mapeamento e composição em `zloc.c`, depois da captura. **Ainda não foi demonstrado que a build utilizada pelo usuário contém essa correção nem que o glifo está correto em runtime.**

Miniaturas examinadas: ContentId prefixo `13a5b5…`, slots 1–10 (19:31 de 03/12 a 00:08 de 04/12); ContentId prefixo `239627…`, slots 1–2 (00:12 e 00:26 de 04/12). Não foi possível transcrever uma legenda cortada com segurança nas miniaturas. Seus 160×120 pixels são insuficientes para tirar conclusão sobre linhas pequenas; para confirmar uma cena é preciso o screenshot original ou uma captura de resolução cheia após restauração controlada, respeitando a versão exata do módulo do state.

## 3. Caminho do texto e falha de dimensão

1. `src/event/script.c:545-575,599-645` mostra páginas/linhas de NPC; `src/event/play.c:573-600` usa uma janela para mensagens de eventos. Ambos passam por `bitmap_init_window` e `bitmap_print`.
2. `ports/zeebo/tools/gen_patch.py:146-187` aplica `zloc_translate` no `bitmap_print` e reconhece glifos UTF-8 Latin-1. O conteúdo traduzido é buscado no `.ztx` por hash do original; telas com outros mecanismos não devem ser presumidas iguais.
3. `src/system/util.c:23-27,49-60,79-89,755-764,894-920` define glifo 24×24, `LINE_SPACING=4`, `WINDOW_X=70`, `WINDOW_WIDTH=500`, `MESSAGE_Y=384`, `MESSAGE_HEIGHT=52`. `bitmap_init` arredonda cada dimensão da textura à próxima potência de dois: **512×64**, com buffer estático `message_window_memory` de `512 * 64` pixels de 16 bits mais 16 pixels de alinhamento.
4. `bitmap_newline` avança 28 px e `bitmap_put_char` testa/corta contra `texture_height`, não cria páginas nem aumenta a área. Em `bitmap_draw`, a faixa de fundo vai de x=0 a `SCREEN_WIDTH`, enquanto o texto começa em `WINDOW_X`; portanto a faixa já é larga na tela, mas a área da textura/texto é limitada separadamente.
5. Uma falha horizontal também pode produzir linha extra: o renderer verifica a largura real do glifo contra a largura da **textura** e muda de linha automaticamente. O gerador usa contagem de caracteres, mas a fonte é proporcional (`font_widths.inc` e `zloc_utf8_width`), então um limite de 44/48 caracteres não garante que o texto caiba em pixels.

### Prova isolada executada

Um pequeno harness temporário compilou as funções `bitmap_newline` e `bitmap_put_char` copiadas diretamente de `src/system/util.c`; usou quatro glifos sintéticos totalmente preenchidos, 24×24, e sentinela depois do buffer. Resultado real:

```text
texture=512x64  ink_rows=[24,24,8,0]   guard=OK
texture=512x128 ink_rows=[24,24,24,24] guard=OK
```

As quatro posições de início são 0, 28, 56 e 84 px. A prova demonstra a limitação vertical da rotina, não executa o port completo, não verifica o conteúdo visual dos glifos nem testa a GPU. O harness foi gerado em `$TMPDIR/sa1-subtitle-audit/probe_bitmap_rows.c`; é temporário e pode ser removido pelo ambiente.

### Limites horizontais: risco de memória adicional

`bitmap_put_char` (`src/system/util.c:362-413`) verifica o fim da linha usando a largura proporcional do caractere, mas escreve a célula inteira de **24 pixels por linha**, inclusive pixels transparentes. O teste vertical não impede que parte da célula cruze a borda horizontal. Uma sonda compilando a mesma rotina, com cursor x=509, y=56 e largura de glifo 3, observou **5 pixels de 16 bits escritos além dos 16 pixels extras declarados** depois da textura de 512×64. Uma segunda sonda chegou a essa posição por duas quebras, 72 caracteres `!` e dois apóstrofos, com as larguras reais 5 e 3, sem forçar o cursor. Ambas usam glifos sintéticos; uma simulação estática de 3.988 referências não centralizadas dos 20 bancos de campo com o `.ztx` identificado abaixo não encontrou esse acesso. Isso confirma a falha condicional da rotina, **não demonstra corrupção ocorrendo nas cenas do usuário**.

Além disso, os modos centralizados (`bitmap_print_centered`/`bitmap_print_block`, `src/system/util.c:450-513`) podem calcular `cursor_x` negativo quando o texto é mais largo que o bitmap. Em outra sonda isolada com 30 letras `W`, largura de linha 718 e bitmap lógico de 500, o cursor inicial foi -109 e **109 pixels de 16 bits anteriores ao buffer foram alterados**. Não foi demonstrado que um diálogo real desta amostra acione essa condição. Ao implementar o novo layout, testar e corrigir limites horizontais e verticais antes da escrita para glifos proporcionais, centrais, acentuados e textos longos; margem/alinhamento posterior não substitui clipping correto. As sondas `probe_bitmap_boundary.c` e `probe_bitmap_center.c` também ficam no scratch temporário.

## 4. Levantamento do corpus — não confundir referências com falas únicas

Análise em leitura do `build/zeebo/ptbr.ztx` existente em 04/12 00:52:03, SHA-256 `8066a6e1a208b457b445e61c2de8782e8dc428b68221ab23aebed35f9f352c63`, cruzado por FNV-1a com os **20** `build/zeebo/{ss,mr,past}_mes_*.bin` usando o parser existente `_parse_field_messages` (`gen_ptbr.py:1187-1229`). O `.ztx` analisado é posterior às capturas de 03/12; não se presume que seja o mesmo blob instalado nos screenshots ou states.

- **3.040** entradas totais no `.ztx`; **2.522** não começam com TAB, incluindo vários contextos, não apenas caixas de diálogo.
- Na amostra dos 20 bancos de campo: **3.988 referências** de texto encontradas e mapeadas por hash; **948 referências** apontam para textos com pelo menos três linhas explícitas, correspondendo a **262 hashes únicos**. Uma mesma fala aparece em mais de um ramo e/ou personagem; 948 não significa 948 diálogos independentes, nem prova que todos os ramos sejam acessíveis.
- Das 948 referências: **694** com três linhas, **229** com quatro, **9** com cinco e **16** com seis. Um exemplo de quatro linhas é o hash `1b84f2bc62c8d3e6`, em `mr_mes_a.bin`, linha de script 1, ramo 0, item 2: `Eles querem que eu pare com / essas bobagens e volte pra casa. / Os pais nunca entendem. / Eu vou fazer o que eu quiser!`. Cada `/` representa uma quebra real. É conteúdo encontrado nos arquivos, não captura de uma execução desse ramo.
- Um cálculo estático com os avanços da fonte atual encontrou **12 referências em campo, 5 hashes únicos**, com ao menos uma linha de avanço estimado superior a 512 px. Por exemplo, `4b0feaa8a1191b60` em `mr_mes_a.bin` tem duas linhas explícitas; a segunda avança aproximadamente 579 px e pode sofrer quebra adicional. A soma inclui o espaçamento final: é uma triagem por métrica de fonte, não uma medição visual ou contagem de falhas confirmadas em runtime.
- `_reflow_by_width` em `gen_ptbr.py:1356-1385` tenta limitar linhas longas por quantidade de caracteres, mas não ajusta entradas cujas linhas já têm até 48 caracteres, mesmo que haja três ou mais. Seu teto de três linhas não torna a janela capaz de exibir três. `_wrap_to_slots` pode juntar o excedente na última linha (`:1338-1353`), que pode ficar larga demais. Isso não apaga necessariamente bytes: a perda pode acontecer no desenho.
- O tratamento de `SUMMARY` é diferente: `_fit_summary_lines` possui um caminho que usa `text[:52]` para slot único (`gen_ptbr.py:1415-1453`). Na chamada de `_reflow_pt_summary` em PT, esse caminho é inalcançável: páginas com menos de dois textos são ignoradas (`:1321-1326`); além disso, `summary_pt.json` sobrescreve parte do resultado no fim. A extração EN/ES usa outra chamada (`:1773-1812`) que admite um único `body_tok`. É um **risco condicional de truncamento de conteúdo no resumo**, sem demonstração de ocorrência em uma página real; não atribuí-lo às capturas de Tikal ou NPC.

## 5. Proposta de implementação — quatro linhas sem encolher a fonte

1. **Janela de mensagens, não todo bitmap:** delimitar os caminhos de NPC/evento/Tikal que usam `bitmap_init_window` e manter menus, escolhas e resumo com suas regras próprias. Preservar idioma JP e o comportamento de controle `\t`/`\a`, duração, áudio, espera por botão e flags do script.
2. **Altura:** quatro linhas de glifos de 24 px com três intervalos de 4 px ocupam **108 px**. O buffer de origem de 512×128 ocupa **128 KiB**, contra 64 KiB atuais em 16 bpp, sem contar os 16 pixels extras. Com o y atual de 384, quatro linhas ultrapassariam a tela de 480 px; é preciso reposicionar a janela e testar margens e sobreposição com VMU/HUD. Para manter os 128 px da textura integralmente na tela, y ≤ 352; a área lógica de 108 px, por si só, exige y ≤ 372.
3. **Largura maior:** o texto atual tem largura lógica de 500 e textura de 512. Ultrapassar 512 px lógicos, por exemplo 560, arredonda a textura para **1024×128** e o buffer de origem em 16 bpp para **256 KiB**: aumento de 192 KiB em relação ao atual, sem contar os pixels extras. Isso não é uma medida da memória total em GPU: o caminho de upload depende do `bpp` e pode alocar buffers temporários RGBA8888 e converter para formatos diferentes (`ztexture.c:281-349`, `zstrip.c:2717-2764`). O dump de hardware anuncia textura máxima de 1024, mas ainda precisamos medir RAM/pico/VRAM e testar alocação, upload, UV e recorte no port e no aparelho. Não esticar a textura inteira de 1024 px para 560: preservar tamanho dos glifos e usar UV/quad compatíveis, testando o código efetivo de `bitmap_draw`.
4. **Buffer seguro:** aumentar coordenadas/altura sem redimensionar `message_window_memory` é inseguro. `bitmap_init` limpa `texture_width * texture_height` pixels no ponteiro recebido, e o buffer atual reserva somente `512×64 + 16` pixels. Fazer a alocação estática ou dinâmica corresponder à textura escolhida, incluindo alinhamento e ciclo de vida; medir `.mod`, heap, VRAM e caminhos concorrentes antes de escolher. Verificar criação/liberação da textura e fallback se houver falha.
5. **Quebra por pixel:** calcular avanços usando a mesma `font_widths`, espaçamento e regra UTF-8 de `bitmap_put_char`, não apenas `len()` ou bytes. Quebrar em limites de palavra, tratar palavras longas e caracteres não suportados e preservar exatamente todo o conteúdo e controles. Testar com acentos, `º`, letras largas/estreitas e pontuação.
6. **Mais que quatro linhas:** paginar sem truncar nem sobrescrever o texto; para mensagens temporizadas e com voz, preservar sincronia e legibilidade. Nos diálogos com botão, não descartar o restante ao avançar. Tratar cuidadosamente buffers de tradução temporários (`zloc_ring[4][512]` em `zloc.c`) e a semântica de `run_pages`, `run_lines`, `run_timed` e `event_message_wait`; não basta inserir `\n` ou aumentar o limite do gerador.
7. **Resumo e outros contextos:** não aplicar alteração de caixa automaticamente a SUMMARY, tela de escolha ou menus de textura. Auditar o caminho `text[:52]` e confirmar que o conteúdo de cada página preserva todos os caracteres, ordenação, `\t`, `\a`, línguas e flags.

## 6. Plano de teste e aceitação

- Primeiro reproduzir no jogo pelo menos um balão de três, quatro e mais de quatro linhas dos bancos de campo, com a build e o `.ztx` identificados; capturar antes/depois em resolução cheia e registrar hash/ramo e contexto. Estados antigos restauram código antigo e podem não aceitar módulo de tamanho diferente: validar com boot limpo após rebuild.
- Unit tests do layout: quatro linhas, quinta/sexta linha, palavras grandes, quebras automáticas, acentos e símbolos, largura exata e além do limite; garantir que todos os caracteres sejam exibidos em ordem, com pixels dentro do buffer e sem cruzar laterais. Incluir guardas imediatamente antes e depois do buffer, cursor negativo em TAB/BEL e célula de 24 px junto à borda direita. Comparar a saída do gerador com a métrica real de fonte.
- Testes de integração: NPCs em Station Square, Mystic Ruins e Past; dicas de Tikal; cutscenes com e sem voz; timed/por botão; tela de escolha, SUMMARY, PT/EN/ES/JP, mudança de idioma, VMU, widescreen, dynres/res3d e controles de legenda. Verificar que o texto não sobreponha interfaces ou saia da tela.
- Testar o `º` usando build posterior ao commit `1a13522` e registrar se a captura continua exibindo ruído.
- Rodar `host-selftest`, `novfp`, build e gates de hash aplicáveis sem regenerar referência para ocultar regressão; o hash de desenho da build com layout alterado pode legitimamente mudar e deverá ser interpretado separadamente. Medir RAM, tamanho de textura, falhas de alocação, frame pacing e desempenho do upload em zeebx e, quando disponível, no Zeebo real.
- Preservar `gfx.cfg`, screenshots e save states do usuário. Não publicar, commitar, substituir pacote instalado ou alterar outros arquivos sem pedido.

## 7. Fontes

`src/system/util.c:23-27,49-60,79-89,202-235,329-413,755-764,894-920`; `src/event/script.c:545-575,599-645`; `src/event/play.c:573-600`; `ports/zeebo/tools/gen_patch.py:146-187`; `ports/zeebo/zloc.c:109-172,186-207,275-324`; `ports/zeebo/tools/gen_ptbr.py:1187-1229,1338-1412,1415-1453,1926-1950`; `build/gen/src/system/util/font_widths.inc`; dumps de extensões do Pedro em `~/Downloads/Telegram Desktop/extensions 2.txt` e `extensions 4.txt`; `frontends/android/src/estado.rs:163-197` do zeebx para o formato das miniaturas. O nome da pasta do frontend não altera o formato observado nos arquivos locais `ZBXT`.
