# Relatório e Plano — Qualidade de Áudio (Espectrograma / Codecs QDSP-5) e Distribuição Split em SD Card (`fs:/card0/`)

Data: 04/12/2026, fuso -03. Escopo: diagnóstico acústico por espectrograma STFT dos artefatos de pratos (> 8 kHz) e sibilância de vozes no pacote `Zeebo eNAND`, matriz de compatibilidade de codecs contra o firmware real `1.1.2_APPS.bin` e o `zeebx`, auditoria de armazenamento NAND/eNAND/`ZeeboMCP`/SD Card cruzando `zeebo-wiki`, wiki TripleOxygen, chat `Zeebo Eterno` e `zsdk` (`554bc93`), e plano de implementação. **Nenhuma mudança de áudio ou SD foi aplicada ao código neste documento.**

---

## 0. Revisão de 04/12/2026: o que é fato, fonte secundária, projeção ou hipótese

Revisão feita depois da primeira versão deste relatório, contra os artefatos do repositório. **Este documento é pesquisa e plano; nada aqui foi implementado nem validado no Zeebo físico.** Onde uma seção abaixo usa linguagem mais forte do que esta tabela (por exemplo "zero perda", "0%" de CPU, "garante", "atômica"), vale a tabela.

| # | Afirmação | Base | Status |
|---|---|---|---|
| 1 | `sa1_tex_ptbr.pak` mede `10.054.549 B` (`9,59 MiB`) | `build/zeebo/sa1_tex_ptbr.pak` | **Fato** (medido em 04/12) |
| 2 | Baseline atual `467,06 MiB` | soma dos componentes da tabela 5.1 (`23,02 + 222,04 + 82,66 + 81,45 + 57,89`) | **Fato** (medido nos pacotes eNAND; o pak PT ainda não está nesse total) |
| 3 | Total Hi-Fi `~607,9–624,4 MiB` | tabela 5.1 | **Projeção**; reservava `2,96 MiB` para o pak PT. Com o pak real o mesmo cálculo dá `~614,6–631,1 MiB`. BGM (`174 MiB`), vozes (`111,4 MiB`) e SFX (`74,5/91 MiB`) não foram regenerados nem medidos como pacote |
| 4 | LSD, buracos e Swish por codec | seção 2 | **Medição limitada**: dois trechos de BGM e uma amostra de voz, não as 198 faixas; vale para o encoder e os parâmetros usados |
| 5 | Vozes nativamente `22.050 Hz` mono nos discos JP e USA | seção 2.3 | **Afirmado no relatório**, não reverificado nesta revisão |
| 6 | "`0,0 dB` de perda / zero perda contra o GD-ROM" | seções 2.3, 3 e 6 | **Não demonstrado.** A voz de referência usada no estudo (`voice_ref22k.wav`) já é IMA ADPCM (`ffprobe`: `adpcm_ima_wav`, `22050 Hz`, mono); recodificá-la no mesmo formato devolveu `259.207` amostras idênticas. Isso é coerente com LSD `0,00 dB`, mas mede o reencode de um sinal já quantizado, não a perda em relação ao ADX do disco |
| 7 | Codecs "nativos no QDSP-5" (`[CONF]`) | seção 3 | **Inferência** da ROM do firmware (strings e tabelas) e do `zeebx`; presença na ROM não prova que o caminho funcione no hardware. **Não testado no console** |
| 8 | Custo de CPU `0%` (DSP) | seção 3 | **Hipótese.** A decodificação no DSP é a premissa; a CPU ainda paga alimentação do stream, E/S e callbacks. Não medido |
| 9 | `IMEDIA_EnableChannelShare` e `AEEMediaUtil_CreateMedia` necessários | seção 3 | **Hipótese** a partir do `zsdk` e da tabela de classes (`AEECLSID_MEDIA` sem construtor na ROM). Não executado no hardware |
| 10 | `ZeeboMCP` copia a pasta inteira do jogo para a NAND ao iniciar pela Z-Wheel | seção 4.1 | **Fonte secundária** (wiki e chat). Não reproduzido |
| 11 | NAND interna de `128 MB` com `30–60 MB` livres; microSD de até `32 GB` FAT32 | seção 4.1 | **Fonte secundária** |
| 12 | Escrita em `fs:/card0/sa1/udata/` com `0x0101414E` | seções 4.2 e 6 | **Hipótese**; está na lista de validação física |
| 13 | Gravação `.tmp` → `Remove` → `Rename` | seções 4.2 e 6 | **Plano, não atômico**: entre `Remove` e `Rename` não existe arquivo final. O comportamento de `IFILEMGR_Rename` sobre destino existente e de queda de energia não foi verificado |
| 14 | Pico de RAM `1,53 MiB` e `> 5,9 MiB` livres | seção 5.2 | **Estimativa por subtração** do heap de `32 MB` e dos tamanhos do `.mod`; **não medida** no console e anterior ao build atual |
| 15 | Maior fala `438,1 KB` e maior SFX `310,3 KB` a `22.050 Hz` | seção 5.2 | **Medição nos assets**; refazer depois de regenerar os pacotes |

---

## 0.1. Auditoria de 08/12/2026 contra fontes primárias

Conferido agora (sem build, sem teste, sem hardware): código do port, `zsdk-src` (`554bc93`), `zeebx-emu`, `1.1.2_APPS.bin` (`~/projects/zeebo-lle/nand/`), `minmemnode.dat` real (`~/projects/zeebo-exploit-z2shell/mod/274755/`), a wiki TripleOxygen local e os `.mp3` em `~/.Tuxality/Infuse/brew/`.

**Confirmado:**
- `zaudio.c` não chama `IMEDIA_EnableChannelShare` e usa `ISHELL_CreateInstance(AEECLSID_MEDIA)` (linhas `304, 851, 955, 1294`); `zsdk` chama `EnableChannelShare` em `zeebo_audio.cpp:80,113,260,285` e cria a mídia por `AEEMediaUtil_CreateMedia`; o `docs/08` do `zsdk` cita o Developer Guide 9.5.1.1. A necessidade no hardware continua **hipótese** (item 9).
- Referências de linha: `zaudio.c:943` (limite `1 MiB`), `1018` (4 objetos), `1023` (`SFX_MAXCLIP`), `fname/loopfile[48]`, `zfile.c:404` (`Remove` antes de gravar). `AEEMediaUtil.c` do SDK abre `MMD_FILE_NAME` com `IFILEMGR_OpenFile(..., _OFM_READ)` (linhas `190` e `233`).
- ROM `1.1.2_APPS.bin`: `OggS`/`vorbis`/`opus` com `0` ocorrências; `audio/aac` `3`; `audio/mp3` `4`; `audio/wav` `4`; `HCC_FAT_LFN_UNI` `1`; `0x0101414E = r  / rw :/card0` presente. Presença de string não prova funcionamento (item 7).
- `zsdk`: template do `.mif` traz `0x07AF` e a dependência `0x0101414E`; trava de escrita só em `fs:/~/` e `fs:/card0/` (`zeebo_fs.cpp:53`); `IFILEMGR_Rename` **falha se o destino existe**, e a recuperação do `.tmp` só foi testada no emulador (`docs/07`).
- Wiki: NAND com `30–60 MB` livres, `ZeeboMCP` copiando o jogo da eNAND para a NAND só ao abrir pela Z-Wheel, e `Memory Copy` copiando só `mif`, `mod` e `lctsys`. `minmemnode.dat` fica em `mod/274755/`, com `DEFAULT = 12M`.
- Aritmética: `23,02 + 222,04 + 82,66 + 81,45 + 57,89 = 467,06`; `614,6` e `631,1` MiB e os deltas `+147,5/+164,0` batem; `1,53 MiB` de pico e `4,37 MiB` de sobra batem; `82,66 = 61,20 + 21,46`.

**Corrigido neste arquivo:** (a) "`70/70` CBR" era falso: `track5.mp3` do `quake2res` é VBR (`Xing`); (b) o motivo de `minmemnode` "`> 32 MB` força reinício" é inferência, e `32.666.000 B` é menor que `32 MiB`; (c) `35403000` para o SA1 é cópia do Ridge Racer; (d) linha do `file.rs` imprecisa; (e) a lista "10 trilhas de FMV" tem muito mais de 10 nomes.

**Contrapeso do próprio `zsdk`:** `docs/12` diz que `fs:/card0/udata` é "suposição sem respaldo no guia" e recomenda `fs:/~/udata/`; `docs/07` marca `fs:/card0/` como "sim, não comprovado no console". Isto reforça o item 12: a escrita de saves no SD é hipótese, e o plano deve manter `udata/` local como caminho primário até teste no aparelho.

**Não reverificado:** métricas STFT da seção 2 (nem o script, que não está versionado), a afirmação de que as vozes do GD-ROM JP/USA são nativamente `22.050 Hz` (itens 5 e 6), os tamanhos dos pacotes, o `AEECLSID_MEDIA` sem construtor na ROM, o custo de CPU de MP3/IMA no QDSP-5 e todo o comportamento no console físico.

---

## 1. Diagnóstico do estado atual e causa dos artefatos (> 8 kHz)

### 1.1. Inventário real medido nos pacotes atuais

| Categoria | Original Dreamcast (GD-ROM) | Árvore solta (`Zeebo Port`) | Pacote enxuto atual (`Zeebo eNAND`) |
|---|---|---|---|
| **Músicas (BGM)** | `120` `.ADX` CRI 4-bit, `44,1 kHz` estéreo (`~397 kbps`), `501,15 MiB` | `198` `.mp3` CBR `128 kbps`, `44,1 kHz` estéreo, `255,01 MiB` | `198` `.mp3` CBR Joint-Stereo `44,1 kHz` (`64` soltos = `61,20 MiB` + `134` curtos `< 512 KB` em `sa1_bgm.pak` = `21,46 MiB`, total **`82,66 MiB`**): **`80 kbps`** em `9` faixas prioritárias e **`64 kbps`** nas demais `189` faixas |
| **Vozes de história / Tikal** | `EVENT_ADX.AFS` (JP, `2.088` clipes, `72,15 MiB`) e `EVENT_ADX_US.AFS` (EN, `2.044` clipes, `62,18 MiB`), CRI ADX `22.050 Hz` mono (`~99 kbps`) | JP `event_adx.zva`: IMA ADPCM 4-bit `22.050 Hz` mono (`60,76 MiB`); EN `event_adx_en.zva`: `16.000 Hz` mono (`36,30 MiB`) | JP `event_adx.zva` (`45,15 MiB`) + EN `event_adx_en.zva` (`36,30 MiB`): ambos **IMA ADPCM 4-bit `16.000 Hz` mono** (`~64 kbps`, total **`81,45 MiB`**) |
| **Efeitos e gritos in-game (SFX)** | `113` bancos `.MLT` (JP) + `17` `*_E.MLT` (EN), Yamaha AICA ADPCM/PCM | `113` `.zsf` (`ZSF1`), IMA ADPCM `22.050 Hz` mono sem deduplicação (`9.283` slots = `165,26 MiB`) | `sa1_sfx.pak` (`113` bancos `ZSF2` -> `3.307` ondas únicas = `48,07 MiB`) + `sa1_sfx_en.pak` (`16` bancos `ZSF1` EN = `9,82 MiB`): **IMA ADPCM 4-bit `14.000 Hz` mono** (`~56 kbps`) |
| **Áudio de FMVs (`.SFD`)** | `10` vídeos Sofdec com trilha ADX embutida | Reencodados sem trilha duplicada (`-an`) | `sa1_video.pak` MPEG-1 `320×240 @ 30 fps` (`-an`); o motor dispara a BGM `.mp3` e os SFX sincronizados por cima |

### 1.2. Mapeamento dos assets em Menus, Station Square, Mystic Ruins e Emerald Coast

- **Menus (`modules/advertise/sound.c` + `src/progress/title.c`):**
  - BGM: `mainthem.mp3` (`80k`, 4m32s, abertura), `title2.mp3` (`80k`, 13,1 s, tela Press Start), `title.mp3` (`80k`, 57,6 s, menu principal), `option.mp3` + `_lp` (`64k`, File Select e Options), `charactr.mp3` + `_lp` (`64k`, seleção de personagem), `trial.mp3` + `_lp` (`64k`, Trial/Subgame), `advsonic..advbig` + `_lp` (`64k`, telas de resumo) e vinhetas `titl_ss`, `titl_mr1`, `titl_mr2`, `titl_egg` (`64k`).
  - SFX de UI: `mobile1.zsf` (`221` sons; carregado por `advertise_sound_init` porque o Bank 0 comum contém `SE_MENU_OPEN/CLOSE/MOVE/CHOOSE/CANCEL/NOTICE`) e `eggcarrier.zsf` na tela de título inicial (`STAGE_PRACTICE = 0`).
  - Vozes: `event_adx.zva` / `event_adx_en.zva` (chamadas dos nomes na roda: slots `719`, `677`, `660`, `594`, `612`, `639`, `403`, avisos de VMU e `summary_voices[9][9]`).
- **Station Square (`modules/adv00/station_square.c`, stages `26..28`):**
  - BGM: `s_square.mp3` (`4,7 s`) + `s_square_lp.mp3` (`90,7 s`, `64k`), `jingle_1..5` + `_lp` (`64k`), `titl_ss.mp3`. Esgoto (`GESUI`) desliga BGM e mantém só ambiência.
  - SFX: `stationsquare.zsf` (`246` sons: tráfego/buzinas, portas do hotel, trem, água corrente `SE_GESUI`, hall/mar `SE_HOTEL`) + par do personagem ativo (`p_*.zsf` + `v_*.zsf`).
- **Mystic Ruins (`modules/adv02/mystic_ruins.c`, stage `33`):**
  - BGM: `mstcln.mp3` (`11,3 s`) + `mstcln_lp.mp3` (`107,7 s`, `64k`), `finaleg1.mp3` + `_lp` (`64k`, exterior da base do Eggman no Ato 4), `tical.mp3` + `_lp` (`64k`).
  - SFX: `mysticruin.zsf` (`255` sons: vento, cachoeira, pássaros/insetos da selva, grama `SE_RUSTLE/SWISH`, trem/vagão, pedras e portões) + par do personagem (`p_*.zsf` + `v_*.zsf`).
- **Emerald Coast (`modules/stg01/beach.c`, stage `1`):**
  - BGM: `ecoast1.mp3` (`42,8 s`) + `ecoast1_lp.mp3` (`69,3 s`, `64k`), `ecoast2.mp3` + `_lp` (`64k`), `ecoast3.mp3` + `_lp` (`64k`), `fishing.mp3` + `_lp` / `fishget` / `fishmiss` (Big) e jingles `rndclear`, `speedup`, `invncibl`, `one_up`, `hurryup`, `continue` (`64k`).
  - SFX: `emeraldcoast.zsf` (`196` sons: Bank 0 global de anéis/molas/monitores + ondas contínuas `SE_WAVES/SURF`, orca e ponte `SE_ORCA_SPLASH/BRIDGE/CRASH`, golfinhos, rampas) + par do personagem (`p_*.zsf` + `v_*.zsf`).

---

## 2. Estudo objetivo por espectrograma (eficiência vs qualidade)

O script de benchmark STFT (`2048` amostras Hann @ `44,1 kHz`, alinhamento temporal por correlação cruzada) comparou os masters `.ADX` originais do GD-ROM japonês contra `libmp3lame`, `libvorbis`, `aac`, `libopus` e `adpcm_ima_wav`. Os espectrogramas gerados nesta sessão ficam em `$TMPDIR/audio_study/{spec_mainthem.png,spec_ecoast1.png,spec_voices.png}`.

Métricas medidas na banda crítica de pratos (`8–16 kHz`):
- **Corte (`-38 dB`):** frequência onde o passa-baixa do encoder elimina o topo do espectro.
- **LSD `8–16 kHz` (dB):** distância log-espectral RMS nos quadros ativos contra o master `.ADX`.
- **Buracos (`%`):** fração dos bins tempo-frequência em `8–16 kHz` atenuados em `> 10 dB` abaixo do original.
- **Swish (dB):** desvio-padrão da modulação espúria do envelope temporal em `8–16 kHz` — mede diretamente o artefato psicoacústico de *"birdies" / sibilância aquosa* quando o codec zera e religa bandas de fator de escala MDCT quadro a quadro.

### 2.1. Rock — *Open Your Heart* (`mainthem.adx`, janela `t = 32..40 s`, crash/ride + guitarra)

| Codec / Perfil | kbps real | BGM total (198 faixas) | Corte (-38 dB) | LSD 1–8 kHz | LSD 8–16 kHz | Buracos >10 dB | Swish (modulação) |
|---|---:|---:|---:|---:|---:|---:|---:|
| **MP3 64k CBR (atual fases)** | `64,6` | `82,0 MiB` | `11,1 kHz` | `7,94 dB` | **`20,16 dB`** | **`80,2%`** | **`3,57 dB`** |
| **MP3 80k CBR (atual vocais)** | `80,8` | `102,4 MiB` | `13,2 kHz` | `5,46 dB` | **`14,41 dB`** | **`49,1%`** | **`0,84 dB`** |
| MP3 96k CBR | `96,9` | `122,9 MiB` | `15,1 kHz` | `4,39 dB` | `9,25 dB` | `22,6%` | `0,47 dB` |
| MP3 VBR `-V6` | `111,6` | `141,5 MiB` | `16,0 kHz` | `4,57 dB` | `7,43 dB` | `14,3%` | `0,41 dB` |
| **MP3 128k CBR** | `129,2` | `163,9 MiB` | `16,0 kHz` | `2,95 dB` | **`4,91 dB`** | **`5,7%`** | **`0,33 dB`** |
| MP3 VBR `-V4` | `139,9` | `177,5 MiB` | `16,0 kHz` | `3,22 dB` | `4,16 dB` | `3,3%` | `0,29 dB` |
| **MP3 160k CBR** | `161,5` | `204,8 MiB` | `17,2 kHz` | `2,06 dB` | **`3,12 dB`** | **`1,5%`** | **`0,20 dB`** |
| MP3 VBR `-V2` | `175,2` | `222,2 MiB` | `17,2 kHz` | `2,19 dB` | `2,69 dB` | `0,7%` | `0,18 dB` |
| Vorbis `-q2` (~96k) | `94,6` | `120,0 MiB` | `16,5 kHz` | `4,23 dB` | `4,61 dB` | `3,8%` | `0,37 dB` |
| AAC-LC 96k (ffmpeg nativo) | `98,4` | `124,8 MiB` | `15,8 kHz` | `4,55 dB` | `6,73 dB` | `12,7%` | `1,78 dB` |
| Opus 64k | `64,1` | `81,3 MiB` | `20,0 kHz` | `4,30 dB` | `5,32 dB` | `6,4%` | `0,30 dB` |
| Opus 96k | `93,0` | `117,9 MiB` | `20,0 kHz` | `3,38 dB` | `4,27 dB` | `3,9%` | `0,31 dB` |
| IMA ADPCM `44,1 kHz` estéreo | `355,4` | `450,8 MiB` | `22,1 kHz` | `0,80 dB` | `1,62 dB` | `0,2%` | `0,09 dB` |

### 2.2. Jazz Fusion — *Emerald Coast 1* (`ecoast1.adx`, janela `t = 4..12 s`, chimbal/ride em semicolcheias)

| Codec / Perfil | kbps real | BGM total (198 faixas) | Corte (-38 dB) | LSD 1–8 kHz | LSD 8–16 kHz | Buracos >10 dB | Swish (modulação) |
|---|---:|---:|---:|---:|---:|---:|---:|
| **MP3 64k CBR (atual fases)** | `64,6` | `82,0 MiB` | `11,2 kHz` | `7,58 dB` | **`20,19 dB`** | **`76,4%`** | **`3,13 dB`** |
| **MP3 80k CBR (atual vocais)** | `80,8` | `102,4 MiB` | `13,2 kHz` | `5,50 dB` | **`15,09 dB`** | **`49,0%`** | **`1,05 dB`** |
| **MP3 128k CBR** | `129,2` | `163,9 MiB` | `16,6 kHz` | `3,05 dB` | **`4,76 dB`** | **`5,2%`** | **`0,26 dB`** |
| **MP3 160k CBR** | `161,5` | `204,8 MiB` | `17,3 kHz` | `2,27 dB` | **`3,11 dB`** | **`1,5%`** | **`0,19 dB`** |
| Vorbis `-q2` (~96k) | `89,5` | `113,5 MiB` | `16,6 kHz` | `4,73 dB` | `5,29 dB` | `5,9%` | `0,43 dB` |
| AAC-LC 96k (ffmpeg nativo) | `98,5` | `125,0 MiB` | `15,8 kHz` | `4,48 dB` | `6,63 dB` | `11,4%` | `1,35 dB` |
| Opus 96k | `92,7` | `117,6 MiB` | `20,0 kHz` | `2,87 dB` | `4,73 dB` | `5,5%` | `0,33 dB` |

**Conclusão acústica para BGM:** em `MP3 64k CBR` a `44,1 kHz`, o encoder corta em `11,2 kHz` e apaga intermitentemente `76%–80%` dos bins entre `8` e `11,2 kHz` (`Swish = 3,13–3,57 dB`). Passar para **`MP3 128k CBR` nas faixas gerais e `MP3 160k CBR` nas faixas de rock/jazz fusion/vocais** derruba o `Swish` em **12x a 18x** (`0,19–0,26 dB`) e estende os harmônicos limpos de pratos até `16,6–17,3 kHz`.

### 2.3. Vozes de história (`event_adx` slot `#197`, master `22.050 Hz` confirmado em ambos os discos JP e USA Rev A)

| Codec / Perfil de Voz | kbps real | Total JP + EN (`2.088 + 1.844` falas) | Corte (-38 dB) | LSD 1–4,5 kHz | LSD 4,5–10,5 kHz (sibilantes) |
|---|---:|---:|---:|---:|---:|
| **IMA ADPCM `16 kHz` (atual eNAND)** | `64,9` | `81,5 MiB` | `8,1 kHz` | `2,69 dB` | **`13,31 dB`** |
| **IMA ADPCM `22,05 kHz` (nativo DC)** | `88,6` | **`111,4 MiB`** | **`11,0 kHz`** | **`0,00 dB`** | **`0,00 dB`** |
| Vorbis `-q1` mono (`22,05 kHz`) | `37,2` | `47,0 MiB` | `11,0 kHz` | `5,25 dB` | `6,71 dB` |
| Opus `32k` mono wideband | `33,0` | `41,7 MiB` | `10,2 kHz` | `3,82 dB` | `5,67 dB` |

Nota verificada na Track 3 do disco USA Rev A (`SONICADV/EVENT_ADX_US.AFS`, `62,18 MiB`, `2.044` clipes): as vozes inglesas no Dreamcast também são nativamente **`22.050 Hz` mono** (apenas as BGM `.ADX` soltas haviam sido reduzidas para `32 kHz` no disco americano). Restaurar `22.050 Hz` elimina 100% do corte de sibilantes (`S / SH / CH`) tanto em japonês quanto em inglês por `+29,9 MiB` totais.

---

## 3. Matriz real de compatibilidade de codecs no Zeebo (`1.1.2_APPS.bin` vs `zeebx`)

Cruzamento direto contra a imagem de firmware real `1.1.2_APPS.bin` (`zeebo-lle`), os `70` arquivos `.mp3` comerciais extraídos em `~/.Tuxality/Infuse/brew/`, o `zeebx` e `zsdk` (`554bc93`):

| Codec / Caminho | Firmware físico `1.1.2_APPS.bin` (`QDSP-5`) | Emulador `zeebx` atual | Custo CPU ARM11 | Riscos e observações medidas |
|---|---|---|---|---|
| **MP3 CBR (`128k` / `160k`, `44,1 kHz`)** | **[CONF] Nativo no QDSP-5** (`audio/mp3`) | **[CONF] Nativo** (`symphonia`) | **`0%`** (DSP) | **Escolha recomendada.** dos `70` `.mp3` extraídos em `~/.Tuxality/Infuse/brew/`, `69` não têm cabeçalho `Xing` e `1` (`mod/quake2res/music/track5.mp3`, `~50 kbps` médio) tem **`Xing`, ou seja, é VBR** (auditoria de 08/12; CBR dos outros `69` não conferido quadro a quadro; o texto anterior dizia `70/70` CBR). A maioria comercial ser CBR é indício, não regra. Evitar VBR evita erro de `GetTotalTime`/transição `intro -> _lp` no AMSS. |
| **MP3 VBR (`-V4`)** | Decodifica, mas duração/seek sem `Xing` no AMSS é arriscado | **[CONF]** (`mp3.rs:112` lê tag `Xing`) | `0%` (DSP) | Descartado em favor de **CBR `128k/160k`**: mesma qualidade nos pratos sem risco de corte prematuro no console real. |
| **WAV IMA ADPCM `0x0011` (`14k..44,1k`)** | **[CONF] Nativo no QDSP-5** (`audio/wav`, até 4 vozes simultâneas com 1 MP3) | **[CONF] Nativo** (`wav.rs`) | **`0%`** (DSP) | **Escolha recomendada para Vozes (`22,05 kHz`) e SFX (`18–22,05 kHz`).** Custo de CPU não medido no console (a decodificação ocorreria no QDSP-5, segundo a documentação); perda frente ao GD-ROM não demonstrada (seção 0, item 6). |
| **Ogg Vorbis (`.ogg`)** | **AUSENTE** (`0` hits para `OggS`/`vorbis` na ROM) | **[CONF] Nativo** (`symphonia`) | `~6–9%` ARM11 se usar `Tremor` | No console físico exigiria decodificar em software (`Tremor` -> `AEECLSID_MEDIAPCM`), roubando CPU do jogo **e** ocupando 1 dos 4 slots `IMedia` do DSP. |
| **AAC-LC (`audio/aac`)** | **[CONF] Presente** (`3` hits na ROM) | **AUSENTE** (`Cargo.toml` sem `aac`) | `0%` (DSP) | Quebra compatibilidade com builds atuais do `zeebx` e teve `Swish` pior (`1,35–1,78 dB`) no encoder nativo do FFmpeg. |
| **Opus (`libopus` fixed-point)** | **AUSENTE** na ROM | **AUSENTE** no `IMedia` | `~10–14%` ARM11 (BGM) | Exigiria passar todo o áudio por `zmix.c` (`AEECLSID_MEDIAPCM`) para não estourar o teto de `4` objetos `IMedia` (`zaudio.c:1018`), perdendo o offload grátis do QDSP-5. |

### Duas correções obrigatórias em `ports/zeebo/zaudio.c` para o console físico (identificadas via `zsdk` `554bc93` + `1.1.2_APPS.bin`)

1. **`IMEDIA_EnableChannelShare(media, TRUE)` (Zeebo Developer Guide §9.5.1.1, `zeebo_audio.cpp:80,113,260`):**
   - Hoje `ports/zeebo/zaudio.c` não chama `IMEDIA_EnableChannelShare(m, TRUE)` em nenhum `IMedia`. No `zeebx` passa porque o HLE não trava exclusividade, mas no console físico o primeiro `IMedia` (a BGM) bloqueia o canal e faz falhar as vozes e efeitos simultâneos.
2. **`AEEMediaUtil_CreateMedia` / `ISHELL_GetHandler` em vez de `ISHELL_CreateInstance(..., AEECLSID_MEDIA, ...)`:**
   - Em `1.1.2_APPS.bin`, `AEECLSID_MEDIA` (`0x01005500`) é classe base abstrata (**sem construtor** na tabela da ROM), enquanto `AEECLSID_MEDIAUTIL` (`0x0100550D`, `ctor = 0x11072eb9`) está presente. Usar `AEEMediaUtil_CreateMedia` (com fallback para `ISHELL_CreateInstance(AEECLSID_MEDIA)` caso um HLE mínimo não exponha `MediaUtil`) garante funcionamento tanto no console físico quanto no `zeebx`.
   - Além disso, o código-fonte oficial `AEEMediaUtil.c` (`linhas 190–248` do BREW 4.0 SDK) confirma que `MMD_FILE_NAME` abre o caminho diretamente via `IFILEMGR_OpenFile(pfm, (char *)pmd->pData, _OFM_READ)`, comprovando que caminhos `fs:/card0/...` funcionam no `MMD_FILE_NAME` sob o mesmo `IFileMgr`.

---

## 4. Arquitetura de Armazenamento: NAND vs eNAND vs Split Install no SD Card (`fs:/card0/`)

### 4.1. Restrições físicas reais do console (fontes: `tripleoxygen_openzeebo_wiki.md`, `zeebo-wiki` e chat `Zeebo Eterno`)

1. **NAND interna (`128 MB` OneNAND em MCP junto com a SDRAM — insubstituível):**
   - Contém bootloaders, AMSS, BREW (`0:APPS`) e `0:EFS2APPS` (Z-Wheel `mod/274755` = `27,7 MB`).
   - **Espaço livre típico num console saudável: apenas `30 a 60 MB`.** Escrever fora do sandbox ou entupir essa partição inutiliza o console até reparo via JTAG.
2. **Armadilha do `ZeeboMCP` ao iniciar pela Z-Wheel (`0x01006c05`, `fs:/mcp/zmcp.dat`):**
   - Quando um jogo é aberto pela Z-Wheel padrão (sem o patch experimental *"Desabilitar ZeeboMCP"* do Gerenciador Aldebaran), o `ZeeboMCP` **copia a pasta inteira do jogo de `fs:/mmc4/mod/<id>/` (eNAND) para a NAND interna de `128 MB`** antes de executar, movendo de volta ao sair.
   - Se `mod/199258115/` contiver `467–650 MB`, iniciá-lo pela Z-Wheel estoura imediatamente os `30–60 MB` livres da NAND interna (causando o defeito clássico de *"NAND cheia"* / boot travado). Já pelo **BREW AppMgr** (`FIRSTAPP:0` em `flixfile.dat`), o `ZeeboMCP` não roda.
3. **Requisito de RAM na Z-Wheel (`fs:/mod/274755/minmemnode.dat`):**
   - Verificado diretamente no arquivo real `mod/274755/minmemnode.dat` (`2.527 B`) e nas strings de `tectoy.mod`: **`minmemnode.dat` não fica na pasta do jogo (`mod/199258115/`), e sim dentro da própria pasta da Z-Wheel (`fs:/mod/274755/minmemnode.dat`)**, em formato texto INI `ClassID = nodesize` (com `DEFAULT = 12M`).
   - Jogos pesados da própria TecToy como *Ridge Racer* (`0x01087B73 = 35403000`) e *Bejeweled Twist* (`0x0108C1E1 = 32666000`) têm valores de `35.403.000` e `32.666.000` bytes nesse arquivo central. **Inferência** de que isso force a Z-Wheel a reiniciar e abrir o jogo como 1º aplicativo com o heap limpo: o arquivo só descreve a coluna como "minimum node size required" (padrão `12M`, interno `5M`) e não diz isso. Além disso `32.666.000 B` = `31,15 MiB`, **abaixo** de `32 MiB` (`33.554.432 B`), então "`> 32 MB`" só vale em MB decimal. No cadastro do SA1 na Z-Wheel (`tt_game_info`), a proposta é acrescentar `0x0BE07003 = 35403000` (`0x0BE07003` = `199258115` = nosso `AEECLSID_SA1Z`, conferido; o valor `35403000` é o do Ridge Racer copiado, sem medição do SA1) ao `fs:/mod/274755/minmemnode.dat`.
4. **Degradação da eNAND original (`1 GB` `moviNAND` em `fs:/mmc4/`):**
   - Falha crônica dos Zeebos (*"amnésia anterógrada"*): trava permanentemente em **read-only** (tentar gravar save causa reboot) ou exige mod de microSD interno (até `32 GB` FAT32 via driver `HCC_FAT_LFN_UNI ver:3.23`, confirmado em `1.1.2_APPS.bin`).

### 4.2. Solução: Pacote Split (`Console ~23,1 MiB` + `SD Card Frontal fs:/card0/sa1/ ~592–608 MiB`)

Separar o binário executável dos containers de dados resolve simultaneamente o limite de `30–60 MB` do `ZeeboMCP` na Z-Wheel, o desgaste/lentidão do `EMAPPLET > Memory Copy` e os consoles com eNAND em read-only:

1. **Parte 1 — Instalada no console (`sd:/mif/` + `sd:/mod/199258115/` -> `~23,1 MiB`):**
   - `mif/199258115.mif`: hoje `ports/zeebo/tools/gen_mif.py` gera um `.mif` mínimo de `60 B` (1 seção, sem privilégios nem dependências); deve ser estendido (ou compilado via `cifc.exe` seguindo `zsdk_template.mif.in`) para gravar `privs = 0x07AF` (sem `PL_SHARED_WRITE`) e dependência **`0x0101414E` (`AEECLSID_CARD0_ACCESS`**, string literal `0x0101414E = r  / rw :/card0` em `1.1.2_APPS.bin`, conferida; o significado de `r / rw` não foi decodificado), preservando compatibilidade com `miffile.rs` no `zeebx`.
   - `mod/199258115/sa1n.mod` (`23,02 MiB`) + `sa1n.sig` (+ instrução/script opcional para registrar `tt_game_info` e `0x0BE07003 = 35403000` em `mod/274755/minmemnode.dat` caso o usuário use Z-Wheel em vez do BREW AppMgr).
   - Com apenas `23,1 MiB` (mesmo porte de *Tekken 2* `22,4 MB` e *Ridge Racer* `21,6 MB`), **cabe nos `30–60 MB` livres da NAND mesmo sob `ZeeboMCP` na Z-Wheel** e copia rápido via `EMAPPLET > Field Test > Memory Copy`.
2. **Parte 2 — Assets externos direto no cartão SD frontal (`sd:/sa1/` -> `fs:/card0/sa1/`, `~592–608 MiB` projetados — abaixo de 700 MB, mas com margem de só `~69–85 MB`; cabe em SD FAT16 de 1 GB):**
   - Posicionada em `sd:/sa1/` (**fora** de `sd:/mif/` e `sd:/mod/`) de propósito: o `Memory Copy` do `EMAPPLET` copia apenas `mif`, `mod` e `lctsys`, ignorando `sd:/sa1/`. O mesmo cartão SD serve para instalar os `23,1 MiB` uma única vez e já fica no slot frontal fornecendo os assets em tempo de execução.
   - Contém todos os `.pak`, `.zva` e `.mp3` de alta qualidade.
3. **Resolução em cascata e guarda de escrita (`ports/zeebo/zfile.c` + `zaudio.c`):**
   - **Leitura (2 níveis automáticos — essencial para o `zeebx`):** no `zeebx` (`src/machine/file.rs`, comentário de `GetFreeSpaceEx` por volta das linhas `239–250`; não há outra referência a `card0` em `src/`), `fs:/card0/` não é montado e o aparelho é tratado como sem cartão periférico; testar primeiro o diretório local do módulo (`""`) mantém **100% de compatibilidade imediata com o `zeebx`** e com instalações unificadas em microSD interno `mmc4`. Só quando `sa1_ovl.pak` não existir localmente é que `zfile.c` ativa o prefixo `"fs:/card0/sa1/"` (ampliando `n->fname` e `n->loopfile` em `zaudio.c` de `48` para `96` bytes).
   - **Saves e configuração (`udata/`):**
     - Portar a trava `ZSDK_NAND_WRITE_GUARD` (`zeebo_fs.cpp:52–71`): nenhuma escrita/remoção/mkdir é aceita em caminhos `fs:/...` fora de `fs:/~/` ou `fs:/card0/`.
     - Sonda real de escrita no boot: se `fs:/card0/sa1/` existir, tenta criar/gravar um arquivo de sonda em `fs:/card0/sa1/udata/`. Se suceder, grava `gfx.cfg` e `sa1vmu*.bin` no SD (salvando até em consoles cuja eNAND travou em read-only); se o firmware recusar escrita no SD, faz fallback automático para `udata/` local.
     - Gravação por troca (`.tmp` -> `Remove` -> `Rename`, com checagem prévia de `IFILEMGR_GetFreeSpace` e fallback de leitura do `.tmp` no boot, como em `zsdk/src/fs/savegame.cpp`), reduzindo o risco atual de `zfile_write` (`ports/zeebo/zfile.c:404`), que apaga o arquivo antigo antes de concluir a escrita do novo. **Não é uma troca atômica**: entre `Remove` e `Rename` não existe arquivo final, e só o fallback de leitura do `.tmp` cobre uma queda nesse intervalo. O comportamento de `IFILEMGR_Rename` sobre destino existente e de queda de energia não foi verificado; testar cada ponto de interrupção antes de adotar (seção 0, item 13).

---

## 5. Orçamento consolidado de Disco (`< 700 MB`) e RAM (`32 MB`)

### 5.1. Tamanho projetado do pacote com upgrade de áudio (Dual-Audio JP + EN + Texturas PT-BR/EN)

| Componente | Atual medido (`Zeebo eNAND`) | Novo Perfil Planejado (`Hi-Fi QDSP-5`) | Delta |
|---|---:|---:|---:|
| Executável (`sa1n.mod`, na eNAND/console) | `23,02 MiB` | `23,02 MiB` | `0,00 MiB` |
| Containers não-áudio (`ovl` `34,99`, `prs` `89,19`, `tex` `48,79`, `tex_en` `1,89`, `bin` `19,60`, `video` `26,62`, `.png` `0,96`) | `222,04 MiB` | `~231,63 MiB` *(inclui o `sa1_tex_ptbr.pak` gerado em 04/12: `10.054.549 B` = `9,59 MiB`; a estimativa anterior reservava `2,96 MiB`)* | `+9,59 MiB` |
| **Músicas BGM (`198` faixas MP3 `44,1 kHz` CBR)** | `82,66 MiB` (`64k/80k`) | **`~174,00 MiB`** (`160k` CBR em ~45 faixas de rock/jazz/vocais/FMVs + `128k` CBR nas demais) | `+91,34 MiB` |
| **Vozes JP + EN (`event_adx.zva` + `event_adx_en.zva`)** | `81,45 MiB` (`16 kHz`) | **`111,40 MiB`** (`22.050 Hz` IMA ADPCM nativo DC nos dois idiomas) | `+29,95 MiB` |
| **SFX JP + EN (`sa1_sfx.pak` `ZSF2` + `sa1_sfx_en.pak`)** | `57,89 MiB` (`14 kHz`) | **`~74,50 MiB`** (`18 kHz`) ou **`~91,00 MiB`** (`22.050 Hz` nativo DC completo) | `+16,61 a +33,11 MiB` |
| **Total Geral (Console `23,02 MiB` + SD `~592–608 MiB`)** | **`467,06 MiB`** | **`~614,6 MiB` (`18 kHz` SFX) a `~631,1 MiB` (`22.050 Hz` SFX completo)** *(recalculado com o pak PT real; antes `~607,9–624,4 MiB`)* | **`+147,5 a +164,0 MiB`** (abaixo de `700 MB`, com margem de `~69–85 MB` antes de overhead de sistema de arquivos; **projeção**, ver seção 0) |

*(Se o usuário optar pelo pacote somente JP/PT-BR sem dublagem EN, o total cai em `~66 MiB` pela estimativa antiga, que não foi recalculada por componente: `~549–565 MiB` com o pak PT real.)*

### 5.2. Orçamento de RAM dentro do Heap de `32 MB`

- Faixas de BGM `> 512 KB` continuam soltas e tocadas por `MMD_FILE_NAME` (`0 B` no heap da aplicação); apenas intros/jingles `<= 512 KB` ficam em `sa1_bgm.pak` (`MMD_BUFFER`).
- Medição exata em todos os clipes a `22.050 Hz`:
  - Maior fala do jogo inteiro (`event_adx.zva` slot `#2083`): **`438,1 KB`** (`0` clipes acima da trava de `1 MiB` em `zaudio.c:943`).
  - Maior efeito sonoro do jogo inteiro (`e_0024.zsf#5`): **`310,3 KB`** (`0` clipes acima de `SFX_MAXCLIP = 1 MiB` em `zaudio.c:1023`).
- Pico simultâneo teórico extremo (`512 KB` intro BGM em buffer + `438 KB` maior fala + `2 × 310 KB` maiores SFX): **`1,53 MiB`** temporários dentro dos **`> 5,9 MiB` livres** hoje (sobrando **`> 4,3 MiB` livres** no pior instante possível, e `< 0,6 MiB` durante fases normais onde a BGM toca via `MMD_FILE_NAME`).

---

## 6. Plano de implementação passo a passo (para execução futura)

1. **Fase 1 — Blindagem de Hardware de Áudio e VFS/SD em C (`ports/zeebo/zaudio.c`, `ports/zeebo/zfile.c`, `.mif`):**
   - Adicionar `IMEDIA_EnableChannelShare(m, TRUE)` após criar cada `IMedia` em `zaudio.c` e preferir `AEEMediaUtil_CreateMedia` com fallback para `ISHELL_CreateInstance(AEECLSID_MEDIA)`.
   - Ampliar `fname`/`loopfile` em `zaudio.c` para `96` bytes.
   - Implementar em `zfile.c`:
     - Trava `znand_write_allowed(path)` (allowlist `fs:/~/`, `fs:/card0/` e relativos sem `..`);
     - Detecção de prefixo de assets (`""` local primeiro -> fallback `"fs:/card0/sa1/"` em `zpak_mount_all`, `zfile_is_loose`, `zfile_size`, `zfile_read` e `zfile_handle_open`);
     - Sonda de escrita em `fs:/card0/sa1/udata/` com fallback automático para `udata/` local;
     - Gravação por troca `.tmp` -> `Remove` -> `Rename` (não atômica: ver seção 4.2) + fallback de leitura `.tmp` para `sa1vmu*.bin` e `gfx.cfg`, com teste de interrupção em cada passo.
   - Estender `ports/zeebo/tools/gen_mif.py` (ou compilar via `cifc.exe` como em `zsdk_template.mif.in`) para emitir as seções de `privs = 0x07AF` e `deps = { 0x0101414E }` no `199258115.mif` mantendo compatibilidade com `zeebx/src/loader/miffile.rs`, e documentar/gerar a linha `0x0BE07003 = 35403000` para o `fs:/mod/274755/minmemnode.dat` da Z-Wheel.
2. **Fase 2 — Reencode Hi-Fi não destrutivo (`ports/zeebo/tools/pack_enand.py` + `extract_en_assets.py` + `bench_audio_codecs.py`):**
   - Versionar o script reprodutível `ports/zeebo/tools/bench_audio_codecs.py` (sem bytes de ROM no git) para regerar a qualquer momento os espectrogramas comparativos a partir da pasta local `Sonic Adventure 1 (Zeebo Port)`, já que `$TMPDIR/audio_study/*.png` expira em 24 h.
   - Parametrizar `--audio-profile hifi|compact` (padrão `hifi`):
     - `BGM`: `libmp3lame` **CBR `160k`** nas faixas prioritárias/rock/jazz fusion e nas **10 trilhas de FMV CG** — a lista que segue tem bem mais de `10` nomes e mistura BGM de fase, então o conjunto `160k` não está definido (`mainthem`, `title`, `title2`, `sonic`, `sprsonic`, `slh448_1`, `sah448_6`, `sa1_600..sa8_600`, `sa7_300`, `ecoast1..3`, `wndyvly1..3`, `highway1..3`, `skydeck1..2`, `redmntn1..2`, `s_square`, `mstcln`, `boss*`, `chaos*`, `finaleg*`) e **CBR `128k`** nas demais, sempre `44,1 kHz` Joint-Stereo com corte exato nos pontos de loop do ADX;
     - `Vozes JP + EN`: `22.050 Hz` IMA ADPCM mono (`0,0 dB` de LSD contra a referência do estudo; **não** é medida de perda contra o ADX do disco, ver seção 0, item 6);
     - `SFX JP + EN`: `22.050 Hz` IMA ADPCM mono nativo (ou `18.000 Hz`) deduplicado em `ZSF2`.
   - Adicionar flag `--layout split-sd|unified` em `pack_enand.py` gerando:
     - `unified`: tudo em `mod/199258115/` (para `zeebx` e microSD interno `mmc4`);
     - `split-sd`: `mif/199258115.mif` + `mod/199258115/{sa1n.mod,sa1n.sig}` (`~23,1 MiB`) + snippet `minmemnode_sa1.txt` para `mod/274755/minmemnode.dat` + pasta `sa1/` (`~592–608 MiB` prontos para a raiz do cartão SD).
3. **Fase 3 — Validação automatizada e em hardware físico:**
   - Gates no host/emulador: `novfp.sh`, `host-selftest` (incluindo teste unitário da trava de escrita NAND e do fallback `.tmp` / `fs:/card0/sa1/`), `hash_ref.sh check`, smoke no `zeebx` verificando `0` `TRAP OPEN` e `ffprobe` confirmando `128k/160k` CBR e `22.050 Hz`.
   - **Itens marcados para validação no console físico real (1 passe curto):**
     1. Confirmar streaming `MMD_FILE_NAME` de `"fs:/card0/sa1/mainthem.mp3"` no `QDSP-5` (e acionar fallback de buffer se algum firmware rejeitar caminho `card0` no AMSS);
     2. Confirmar escrita real em `"fs:/card0/sa1/udata/"` com `0x0101414E` no `.mif` (ou confirmar que o fallback automático para `udata/` local assume sem erro);
     3. Confirmar o reboot limpo da Z-Wheel 1.0.727 ao registrar `0x0BE07003 = 35403000` em `fs:/mod/274755/minmemnode.dat`.
