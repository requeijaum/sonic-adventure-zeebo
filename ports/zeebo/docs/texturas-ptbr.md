# Texturas PT-BR (lang=pt) — `sa1_tex_ptbr.pak`

## Escolher o pacote (zmenu)
Linha **PACOTE TEXTURAS** (página 1 do zmenu) e chave `textures=auto|jp|en|pt` no `gfx.cfg`:
- `auto` (padrão): segue o idioma das legendas. PT-BR → pacote PT-BR; EN/ES → pacote US; JP → original (ou US se `voice=en`, como no T22). O menu mostra o efetivo ("AUTO: PT-BR").
- `jp`: texturas originais; `en`: texturas US (`sa1_tex_en.pak`); `pt`: pacote PT-BR (`sa1_tex_ptbr.pak`, com EN onde não há PT-BR).
A linha VOZES só controla o áudio (e o `auto` com `lang=jp`). A troca vale para containers carregados depois dela (próxima tela/cena). Lógica pura em `ztexpack.c`, testada no host (`tests/test_ztexpack.c`).

Com o pacote PT-BR ativo o `zfile.c` consulta `sa1_tex_ptbr.pak` **antes** de `sa1_tex_en.pak` e dos `.prs/.pvr` normais. Os paks são opcionais: sem eles nada muda.

## Origem das imagens
Pacote `~/projects/sa1-ptbr-texture-atlas` (variável `SA1_PTBR_ATLAS`), derivado das texturas PT-BR do mod "A Aventura de Sonic (DUB)" (CEGA Traduções, GameBanana 309941). Só a versão compatível (dimensões do slot EN; sem HD). Não versionar imagens nem o pak (material SEGA/mod).

## Gerar e verificar
```bash
python3 ports/zeebo/tests/test_pvr_encode.py                 # encoder PVRT x decoder C real (assets/pvr.c)
python3 ports/zeebo/tools/build_tex_ptbr_pak.py --force      # -> build/zeebo/sa1_tex_ptbr.pak (+ build/sa1_tex_ptbr.report.json)
python3 ports/zeebo/tools/verify_tex_ptbr_pak.py --sheets DIR # estrutura, decodificação C de todo PVRT, erro vs atlas, contact sheets
```
Regra por slot (container na estrutura do PVM **JP**): PT-BR (`ptbr_status == differs_from_en`, fora de `ptbr_rejects.json`) → senão EN (do `sa1_tex_en.pak`) → senão JP. Slots PT-BR são reencodados no `pixel_format`/`data_format` do slot (VQ vira twiddled 0x01). Slots ≥ contagem JP e com dimensão diferente da base são ignorados (relatório).

## GBIX (achado no zeebx)
O jogo acha texturas compartilhadas entre containers (ex.: botões do pause em `CON_REGULAR` e `GAMEOVER`) pelo índice global do PVM **JP**. O pak EN guarda o GBIX do disco US, então esses botões sumiam. O builder do pak PT-BR restaura o GBIX do JP em todos os 920 slots; o gerador do pak EN (`extract_en_assets.py`) ganhou o mesmo ajuste, mas o `sa1_tex_en.pak` atual precisa ser regerado (com o disco USA) para valer no pacote US.

## Exclusões e rejeições (achadas no zeebx)
- `AVA_GTITLE0.PRS` fica fora do pak (padrão no builder): o layout EN do logo não casa com o código JP e o título sai corrompido. **O `sa1_tex_en.pak` (voice=en) contém esse mesmo container; vale testar o título com voice=en.**
- `ptbr_rejects.json` (no atlas): 24 ids revisados como "só arte" (ladrilhos do logo, fundos HD, fonte `B32ASCII`).

## Resultado (04/12/2026)
106 containers, 9,6 MiB, 356 slots PT-BR. Verificado: decoder C aceita todos os PVRT, erro médio máx. 3,1/255. No zeebx (`sa1g.mod`, normal): seleção de arquivo e de personagem em PT-BR; com `lang=jp` 85 de 86 quadros idênticos a sem o pak (1 quadro de fade difere). Também verificado em jogo (DEBUG_TITLE=0, Emerald Coast): o cartão de missão aparece como "Resgate o Tails!" com o pak e em japonês sem ele; só 3 de 101 quadros diferem. `check.sh` com CHECK_GAME=1 passa inteiro (selftest, game.mk 752/752, integrate, novfp, hash gate sem pak, hash gate com pak, LOGO→título→menu). Pause verificado: Continuar/Recomeçar/Sair (pt) contra japonês (jp). Seletor do zmenu verificado (linha aparece, ESQ/DIR muda, salvar grava `textures=`) e os três pacotes por `gfx.cfg` (jp/en/pt) e `auto` por idioma. Não verificado em jogo: letreiros de fase (a fase abriu sem eles), tutoriais, Chao Garden/Race, placares.

## Terminologia (decisão A)
Os nomes do mod nas texturas valem para o texto: `tools/align_ptbr_names.py` aplica, com concordância, Caos (o chefe), Capital Terminal, Ruínas Místicas, Egg Cargueiro, Pisca-Parque, Pisca-Pista, Convés Aéreo, Abrigo Ardente e os nomes de fase (Vale Ventania, Cassinolândia, Monte Magma, Pico Nevasca, Praia Esmeralda, Mundo Perdido, Egg Final, Rodovia Veloz) em `ptbr_dialog.json` e `summary_pt.json`; `gen_ptbr.py` (CURATED_TRILINGUAL) foi editado à mão. Depois: `python3 ports/zeebo/tools/gen_ptbr.py . build/zeebo`. `summary_pt.json` pode ser regenerado por `gen_summary_pt.py`; reaplicar o alinhador.
Limites: frases-fragmento do resumo ficam sem artigo. Egg Vespa/Sapo/Naja, Caça aos Céus, Morro Arenoso e Arrasa Ouriço não aparecem no texto do port (só nas texturas).

## Gate de desenho
`tools/hash_ref.sh` esconde o pak por padrão (`estado_hash.ref` mede o código); `PTBR=1` mantém o pak e usa `estado_hash_ptbr.ref`. `check.sh` roda os dois.

## Pendências
Troca de idioma em jogo só afeta containers recarregados. Revisão visual dos 20 slots esticados e dos letreiros em jogo. Passe físico no Zeebo (Rafael).

## Slots esticados
Dos 19 slots com aspecto diferente do slot DC, todos ficaram legíveis; 3 têm ícones de botão deformados (`tutomsg_big_e__s017`, `tutomsg_big_e__s018`, `tutomsg_tails_e__s004`). Aceitos por enquanto.
