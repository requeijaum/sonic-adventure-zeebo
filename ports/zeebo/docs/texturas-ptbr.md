# Texturas PT-BR (lang=pt) — `sa1_tex_ptbr.pak`

## Escolher o pacote (zmenu)
Linha **PACOTE TEXTURAS** (página 1 do zmenu) e chave `textures=auto|jp|en|pt` no `gfx.cfg`:
- `auto` (padrão): segue o idioma das legendas. PT-BR → pacote PT-BR; EN/ES → pacote US; JP → original (ou US se `voice=en`, como no T22). O menu mostra o efetivo ("AUTO: PT-BR").
- `jp`: texturas originais; `en`: texturas US (`sa1_tex_en.pak`); `pt`: pacote PT-BR (`sa1_tex_ptbr.pak`, com EN onde não há PT-BR).
A linha VOZES só controla o áudio (e o `auto` com `lang=jp`). A troca vale para containers carregados depois dela (próxima tela/cena). Lógica pura em `ztexpack.c`, testada no host (`tests/test_ztexpack.c`).

Com o pacote PT-BR ativo o `zfile.c` consulta `sa1_tex_ptbr.pak` e os `.prs/.pvr` normais; **não** consulta `sa1_tex_en.pak`: os paks PT e EN são mutuamente exclusivos em runtime (`ztex_pak_active` em `ztexpack.c`, testado em `tests/test_ztexpack.c`). O que cai para EN é decidido ao **gerar** o pak PT: slot sem imagem PT-BR usa a do EN, copiada do `sa1_tex_en.pak` presente no build (sem ele, o slot fica como o JP). Se o pak PT não existir, o pacote PT fica igual ao JP; não há segundo lookup. Os paks são opcionais: sem eles nada muda.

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
O jogo acha texturas compartilhadas entre containers (ex.: botões do pause em `CON_REGULAR` e `GAMEOVER`) pelo índice global do PVM **JP**. O pak EN guarda o GBIX do disco US, então esses botões sumiam. O builder do pak PT-BR restaura o GBIX do JP em todos os 920 slots; o gerador do pak EN (`extract_en_assets.py`) faz o mesmo. O `sa1_tex_en.pak` do build foi regerado em 04/12 com o disco USA (`extract_en_assets.py --only tex --jp-dir build/zeebo` num diretório de rascunho, 32 containers sem o título) e o verificador não acusa mais divergência de GBIX; os paks instalados no fullset ainda são os antigos.

## Exclusões e rejeições (achadas no zeebx)
- `AVA_GTITLE0.PRS` fica fora dos dois paks (`TEX_EXCLUDE` em `extract_en_assets.py`): o layout EN do logo não casa com o código JP e o título sai corrompido. Com `textures=en` o título saía com um retângulo cinza no lugar do logo e sem "Press Start"/copyright (zeebx, quadros 361–430 comparados com `textures=jp`); sem o container o quadro do título ficou idêntico ao JP. Consequência: em EN/ES o título aparece com o logo japonês. O verificador reprova o container em qualquer um dos paks.
- `ptbr_rejects.json` (no atlas): 24 ids revisados como "só arte" (ladrilhos do logo, fundos HD, fonte `B32ASCII`).

## Resultado (04/12/2026)
106 containers, 9,6 MiB, 356 slots PT-BR. Verificado: decoder C aceita todos os PVRT, erro médio máx. 3,1/255. No zeebx (`sa1g.mod`, normal): seleção de arquivo e de personagem em PT-BR; com `lang=jp` 85 de 86 quadros idênticos a sem o pak (1 quadro de fade difere). Também verificado em jogo (DEBUG_TITLE=0, Emerald Coast): o cartão de missão aparece como "Resgate o Tails!" com o pak e em japonês sem ele; só 3 de 101 quadros diferem. `check.sh` com CHECK_GAME=1 passa inteiro (selftest, game.mk 752/752, integrate, novfp, hash gate sem pak, hash gate com pak, LOGO→título→menu). Pause verificado: Continuar/Recomeçar/Sair (pt) contra japonês (jp). Seletor do zmenu verificado (linha aparece, ESQ/DIR muda, salvar grava `textures=`) e os três pacotes por `gfx.cfg` (jp/en/pt) e `auto` por idioma. Não verificado em jogo: letreiros de fase (a fase abriu sem eles), tutoriais, Chao Garden/Race, placares.

## Terminologia (decisão A)
Os nomes do mod nas texturas valem para o texto: `tools/align_ptbr_names.py` aplica, com concordância, Caos (o chefe), Capital Terminal, Ruínas Místicas, Egg Cargueiro, Pisca-Parque, Pisca-Pista, Convés Aéreo, Abrigo Ardente e os nomes de fase (Vale Ventania, Cassinolândia, Monte Magma, Pico Nevasca, Praia Esmeralda, Mundo Perdido, Egg Final, Rodovia Veloz) em `ptbr_dialog.json` e `summary_pt.json`; `gen_ptbr.py` (CURATED_TRILINGUAL) foi editado à mão. Depois: `python3 ports/zeebo/tools/gen_ptbr.py . build/zeebo`. `summary_pt.json` pode ser regenerado por `gen_summary_pt.py`; reaplicar o alinhador.
Limites: frases-fragmento do resumo ficam sem artigo. Egg Vespa/Sapo/Naja, Caça aos Céus, Morro Arenoso e Arrasa Ouriço não aparecem no texto do port (só nas texturas).

## Gate de desenho
`tools/hash_ref.sh` esconde o pak por padrão (`estado_hash.ref` mede o código); `PTBR=1` mantém o pak e usa `estado_hash_ptbr.ref`. `check.sh` roda os dois.

## Pendências
Troca de idioma em jogo só afeta containers recarregados. Revisão visual dos slots esticados e dos letreiros em jogo (ver "Slots esticados" abaixo). Passe físico no Zeebo (Rafael). `verify_tex_ptbr_pak.py` reprova GBIX diferente do JP no pak PT, avisa quando o pak EN está nessa situação e reprova `ava_gtitle0.prs` em qualquer um dos dois paks (a exclusão vem de `TEX_EXCLUDE` em `extract_en_assets.py`, usada também pelo builder PT).

## Slots esticados
O atlas marca **20** slots em que o aspecto da imagem do mod difere do slot DC (nota "aspecto do mod AxB != DC CxD: esticado p/ encaixar no slot"). **18** deles entram no pak PT-BR (`ava_emblemview_e__s000` e `tutomsg_big_e__s031` ficaram de fora). Os 18 aplicados, com a razão de aspecto mod/slot: 0,5 em `ava_option_e__s008`, `tutomsg_amy_e__s007` e `tutomsg_tails_e__s004`; 1,25 em `ava_trialactsel_e__s014`; 1,46 em `tuto_cmn_e__s001`; 2,0 em `ava_dlg_e__s003`, `ava_filesel_e__s009`, `ava_vmssel_e__s011`, `ava_vmssel_e__s012`, `tutomsg_big_e__s017`, `__s018`, `__s024`, `__s027`, `tutomsg_e102_e__s014`, `tutomsg_sonic_e__s005`, `__s019`, `__s030` e `tutomsg_tails_e__s010`. (A contagem "19" que este documento trazia antes não bate com o atlas.)

Aparência: todos ficaram legíveis na decodificação offline (folhas de contato do `verify_tex_ptbr_pak.py --sheets`). Ícones de botão deformados em `tutomsg_big_e__s017`, `__s018` e `tutomsg_tails_e__s004`, e `tutomsg_sonic_e__s030` ("Voltar") visivelmente comprimido na horizontal (mod 256×64 num slot 64×32). Aceitos por enquanto; nenhum foi visto em jogo.
