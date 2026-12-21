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
- `ptbr_rejects.json` (no atlas): **21** ids revisados como sem traducao PT (arte/HD, ladrilhos do logo, fonte `B32ASCII`). Para containers que existem no `sa1_tex_en.pak` (AVA_TITLE, AVA_FILESEL, AVA_TRIALACTSEL, GAMEOVER) o slot rejeitado fica com a base **EN** no pak PT (nao JP); `AVA_GTITLE0.PRS` e `B32ASCII.PVR` nao estao em nenhum pak e ficam no arquivo JP solto.
  - Conferido em 21/12/2026: `AVA_TITLE.PRS` slots 0..6 rejeitados e `s010` (`main_tx_in`) sao iguais ao EN no pak PT (inclui "Internet" em vez de `インターネット`); `AVA_FILESEL` s000/s008, `AVA_TRIALACTSEL` s003/s008 e `GAMEOVER` s003 sao identicos entre JP e EN. `B32ASCII` e uma grade de glifos (arte), nao texto traduzivel.
  - `AVA_GTITLE0.PRS`: o JP tem 8 slots (`game_title0_1..8`), o US tem 15 (`game_title_intr_0..6` + pressstart/logos/legal/teamlogo); o atlas so mapeia 0..6 do JP e o slot 7 nao existe no atlas. Misturar o layout US de 15 slots com o codigo JP corrompe o logo (visto no zeebx); por isso o arquivo inteiro fica fora do pak e usa o JP solto.

## Cartoes de missao do E-102 (variantes de 50 aneis)

- `mission_g_b*` (5 arquivos: `beme`, `bfin`, `bhot`, `bred`, `bwin`): sao os cartoes da **segunda missao (50 aneis)** do E-102; `mission_card_find` em `src/hud/overlay.c` os escolhe quando o emblema C existe e o B ainda nao. Eles estao no `1ST_READ.BIN` (nomes `mission_g_b*`), portanto sao alcancaveis em jogo. O atlas e o mod PT ("A Aventura de Sonic") so tinha um cartao por fase do Gamma (`mission_g_eme/fin/hot/red/win_s`, versao de tempo), sem as variantes de 50 aneis.
- Em 21/12/2026 foram gerados os 5 cartoes PT em `~/projects/sa1-ptbr-texture-atlas/textures/ptbr/mission_g_b*_e__s000.png` (arte/fundo limpos a partir do PNG 512x256 do mod, texto novo em Liberation Sans Bold; `mission_g_bred` usa `E-104`, corrigindo o alvo da arte, ao contrario do cartao de tempo do mod que diz `E-105`). Os ids sinteticos `mission_g_beme_e__s000`..`bwin` foram adicionados ao `report.json` do atlas e aos `ALIASES` do builder; o pak PT agora tem 125 containers / 375 slots / 19 aliases.
- `TUTOMSG_KNUCKLES` slot 0: o slot 0 JP e o icone `n_emerald` (256x64, 5 esmeraldas); o slot 0 US e `tprf_06_e` 256x32 ("Jump + A Button") e o PT do atlas (`Saltar + Botao A`) veio desse layout US. O builder ignora com razao: no codigo JP `tutomsg_knuckles_textures[27]` o slot 0 e `n_emerald`, e o pak PT mantem o `n_emerald` JP; o texto EN/PT nao tem slot correspondente no arquivo JP.
- Slots extras US (alem da contagem JP) sao inalcancaveis pelo codigo JP; arrays do decomp conferem: `ava_option_textures[28]` (US 44), `ava_title_textures[15]` (US 16), `tutomsg_tails_textures[17]` (US 19), `obj_mini_cart_textures[43]` (US 48), `tutomsg_sonic_textures[31]` (US 32), `tutomsg_big_textures[33]` (US 34). O builder trunca/ignora esses slots de proposito (21 slots ignorados).

## Nomes JP vs US (aliases)

O disco JP pede alguns `*.pvr` por nomes diferentes dos do disco US, e o atlas foi montado pelo
disco US (`en_only_extra`, sem `jp_container`). O `build_tex_ptbr_pak.py` tem uma tabela
`ALIASES` que injeta a imagem PT-BR do atlas no nome JP correspondente. Conferidos visualmente
(texto e imagem) contra o PVR JP:

- `mission_s_2min.pvr` ← `mission_s_box2min_e__s000`; `2minh` ← `box25min`; `3min` ← `box3min`;
  `4min` ← `box4min`; `4minh` ← `box45min`; `5min` ← `box5min`
- `mission_a_afin.pvr` ← `mission_a_fin_e__s000`; `ahot` ← `mission_a_hot`; `atwi` ← `mission_a_twin`
- `mission_g_aeme.pvr` ← `mission_g_eme_e__s000`; `afin` ← `mission_g_fin`; `ahot` ← `mission_g_hot`;
  `ared` ← `mission_g_red`; `awin` ← `mission_g_win`

Os `mission_g_b*` (cartoes de "50 aneis") agora tem cartoes PT gerados localmente (ver secao acima) e entram por alias (`mission_g_beme.pvr` ← `mission_g_beme_e__s000`, etc.).
Os slots `en_only_extra` de `AVA_OPTION`, `AVA_TITLE`, `TUTOMSG_TAILS` e `OBJ_MINI_CART` que
excedem a contagem JP sao ignorados de proposito (o codigo JP nao os pede).

## Resultado (04/12/2026, atualizado 21/12/2026)

125 containers, 10,81 MiB (11.338.645 B), 375 slots PT-BR, 19 aliases de missao, 21 slots ignorados. Verificado:
decoder C aceita todos os PVRT, erro médio máx. 3,14/255 (cada slot PT-BR comparado ao atlas,
inclusive os aliases). No zeebx (`sa1g.mod`, normal): seleção de arquivo e de personagem em PT-BR; com `lang=jp` 85 de 86 quadros idênticos a sem o pak (1 quadro de fade difere). Também verificado em jogo (DEBUG_TITLE=0, Emerald Coast): o cartão de missão aparece como "Resgate o Tails!" com o pak e em japonês sem ele; só 3 de 101 quadros diferem. `check.sh` com CHECK_GAME=1 passa inteiro (selftest, game.mk 752/752, integrate, novfp, hash gate sem pak, hash gate com pak, LOGO→título→menu). Pause verificado: Continuar/Recomeçar/Sair (pt) contra japonês (jp). Seletor do zmenu verificado (linha aparece, ESQ/DIR muda, salvar grava `textures=`) e os três pacotes por `gfx.cfg` (jp/en/pt) e `auto` por idioma. Não verificado em jogo: letreiros de fase (a fase abriu sem eles), tutoriais, Chao Garden/Race, placares.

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
