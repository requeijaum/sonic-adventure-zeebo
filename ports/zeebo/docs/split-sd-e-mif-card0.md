# Pacote dividido: instalação mínima no console + assets em `fs:/card0/games/sa1/`

Data: 19/12/2026. Estado: implementado no port e validado no zeebx (feature
`external-drive-support` do zeebx-emu + `mount_drive` do zeebx-core 0.1.5). Ainda não
testado no console físico. Build de diagnóstico no volume `ZEEBO` em 19/12/2026
(`sa1g.mod` 24.206.412 B, sha256 `3c47675e…`, `sa1g.mif` 264 B do template zsdk, `sa1_ovl.pak`
36.686.411 B, stamp 0xd571011e). O `.mif` de 80 B do primeiro teste físico e o de 264 B do
template zsdk (título id 1000, sem ícones, privilégios no módulo = 0) não apareceram no Appmgr;
desde 19/12 `gen_mif.py` emite o MIF no layout do Zeebo Backup v0.12 — título id 20, ícones 21/23,
módulo com privilégios `0xFFFF`, applet app_id 20/flags 0 e dependência `(0x5000, 3)` com
`0x0101414E` (13.396 B; ver “O `.mif`”). Ainda falta validar esse MIF no console físico.

## Por que dividir

- NAND interna (128 MB, MCP): guarda sistema + Z-Wheel; num console saudável sobram 30–60 MB.
- eNAND (1 GB, `fs:/mmc4`): é onde o Memory Copy instala os jogos.
- Quando o jogo é aberto pela Z-Wheel, o ZeeboMCP copia a pasta do jogo da eNAND para a NAND
  antes de executar. Um pacote unificado de ~467 MiB estoura a NAND e arrisca o console.
- Com o pacote dividido, o que é instalado no console é só `mif/` + `mod/199258115/`:
  `.mod` de 24.206.412 B (23,08 MiB) + `.mif` de 13.396 B (+ `.sig` vazio) ≈ 23,1 MiB. Os assets
  (~457 MiB: paks, 64 mp3, `event_adx*.zva`) ficam em `fs:/cardN/games/sa1/` no cartão
  SD frontal (ou pendrive USB host; o slot `N` é descoberto no boot). O Memory Copy ignora
  `games/` (ele só copia `mif`, `mod` e `lctsys` de `fs:/card0/`).

## Como gerar

```bash
# 1) build normal do port (o .mif novo sai de ports/zeebo/Makefile -> tools/gen_mif.py)
ports/zeebo/tools/build.sh
# 2) empacotar no layout dividido
python3 ports/zeebo/tools/pack_enand.py build/zeebo <DEST> --layout split-sd
```

Saída em `<DEST>`:
- `install/mif/199258115.mif`, `install/mod/199258115/<mod>.mod` (+ `.sig` vazio, + capa `.png`)
  → copiar a raiz de `install/` para o SD de instalação e rodar EMAPPLET > Field Test > Memory Copy.
- `sd/games/sa1/` (paks, mp3 soltos, zva) → copiar `sd/games` para a raiz do cartão que fica no console.
- `LEIA-ME-split-sd.txt` com os passos.

O `pack_enand.py` valida que o `.mif` instalado tem a dependência `0x0101414E` e falha se não tiver.
O layout `unified` continua o padrão (eNAND/zeebx).

## O `.mif`: privilégios e dependência do cartão

O `.mif` mínimo anterior (60 B) tinha só o registro do applet (20 B); a versão de 80 B adicionava
dependência e privilégios. Ela passou no zeebx e o Memory Copy do console gravou o app em
19/12/2026, mas o applet **não apareceu no Appmgr**. A versão seguinte, de 264 B, reproduzia o
`cifc.exe` 7.10 do Toolset a partir de `zsdk_template.mif.in` (`ModRsc` id 1000, sem ícones,
módulo com privilégio 0 e privs numa seção separada) e também não resolveu no console.

Desde 19/12/2026 `tools/gen_mif.py` emite o **layout do Zeebo Backup v0.12** (alanzice/
zeebo-backup, MIT), que o Alan monta em `app/brew/empacotar.py` e que foi instalado pelo Memory
Copy e listado no menu de aplicativos do console real:

| Registro (tipo, id) | Tamanho | Conteúdo |
|---|---|---|
| ícone 64×64 `(6, 21)` | 12.354 B | BMP 24 bits embrulhado em `\x0c\0image/bmp\0` |
| ícone 16×16 `(6, 23)` | 834 B | idem |
| título `(1, 20)` | 32 B | UTF-16LE com BOM: `Sonic Adventure` |
| módulo `(0x5000, 0)` | 40 B | `0x1002`, zeros, privilégios `0xFFFF` (System), `deps_count=1` |
| applet `(0x5000, 2)` | 20 B | `0x0BE07003`, 0, `app_id=20`, 0, `flags=0` |
| dependência `(0x5000, 3)` | 8 B | `0x0101414E` (AEECLSID_CARD0_ACCESS), 0 |

O cabeçalho tem 6 registros de índice `(tipo, id, seção << 16)` e 6 seções; o arquivo inteiro tem
13.396 B. O título exibido pelo Appmgr é o recurso `(1, 20)`, e os ícones usam os ids 21/23 do MIF
do ZeeUtils; `app_id=20` e `flags=0` também vieram do applet testado (o template `cifc` usava
`app_id=1000` e `flags=0x20000001`). O nome do `.mif` e a pasta em `mod/` devem casar
(`mif/<stem>.mif` + `mod/<stem>/<stem>.mod`): no cartão de teste o layout é `mif/sa1g.mif` +
`mod/sa1g/sa1g.mod`, o mesmo padrão do release do Zeebo Backup (`mif/zeeback.mif` +
`mod/zeeback/zeeback.mod`); o `pack_enand.py`/`release.sh` usam o ID numérico
(`mif/199258115.mif` + `mod/199258115/sa1g.mod`), que também funciona. Não deixar um `.mif`
avulso em `mif/` sem a pasta correspondente em `mod/`.

No zeebx, `library::required_classes` lê os class records do `.mif` e `Machine::set_mif_classes`
fecha o acesso a drives montados para applets sem `0x0101414E` (resposta `EUNSUPPORTED`/`IFile*`
nulo). Só `Opera Mini (277495.mif)` no fullset declara essa dependência.

## Como o port lê os assets (`ports/zeebo/zfile.c`)

- No boot, `zcard_pick()` procura o pacote em `fs:/card0..card7`
  (`fs:/cardN/games/sa1/sa1_ovl.pak`, ou só o diretório `fs:/cardN/games/sa1/`) e escolhe o
  primeiro que existir; sem nada, fica `fs:/card0/games/sa1/`. O mesmo slot vale para todas as
  leituras e para o `sa1_diag.log`. Isso cobre o SD frontal (`card0`) e um pendrive USB host,
  que o hotplug do firmware pode entregar em qualquer `cardN`.
- Toda leitura de asset tenta primeiro o armazenamento do app (`fs:/mod/199258115/`, caminho
  relativo — layout unificado) e, se não achar, `fs:/cardN/games/sa1/<nome>`.
- Cobre os paks (`zpak_mount_all`), arquivos soltos (`zfile_open_read_asset` em `zfile_read` e
  `zfile_handle_open`), `zfile_size`, `zfile_loose_path`/`zfile_is_loose` e o `IMedia` de áudio
  (`zaudio.c`: `fname` 96 B; `loopfile` virou `loopsrc`/`src` de 48 B para o nome original).
- Nunca vai para o cartão: `udata/`, `prof.cfg`, `gfx.cfg`, `drawdist.cfg`, `dynres.cfg`,
  escrita/remoção/mkdir e caminhos já absolutos (`fs:/...`). Há um log único
  `sa1z: zcard <fs:/cardN/games/sa1/> = 1` quando o cartão é usado.

## Validação feita (zeebx, build `ZMAT=2 ZFMA=1 ZEXACT=2 ZFLOATS=1 ZRZ=2 AUDIO=1`)

- Layout dividido com hardlinks (`.mod`/`.mif` em `mod/`+`mif/`, 2443 assets em `sd/games/sa1/`) e
  `zeebx run ... --card0=<sd> --seconds=60 --serial=...`: `zcard` logado, **0 `gdFsOpen MISS`**,
  **0 TRAP**, áudio ligado, mesmo fluxo de boot/filme do layout unificado.
- `diff` dos logs serial (sem timestamps) unificado x dividido: a única diferença é a linha
  `zcard` (e um `udata/gfx.cfg` gerado no primeiro boot do perfil).
- Teste negativo com o `.mif` antigo de 60 B (sem dependência): o zeebx nega o cartão e o jogo
  para em 40 ms com `TRAP READ` ao tentar o primeiro asset — a dependência é realmente exigida.
- Testes unitários do zeebx: `a_mounted_card_is_the_host_folder_and_requires_the_mif_dependency`,
  `required_classes_reads_the_dependency_records_of_the_mif`, `the_card_slots_come_from_the_ini`
  e os 3 novos de `brew::vfs` no zeebx-core. Smoke de `--card0` em `zeebx run`/`session` com jogo
  oficial.
- Cartão FAT32 real (label `ZEEBO`, 29G, montado em `/media/rafaelfrequiao/ZEEBO`): o pacote
  dividido foi gravado no volume (`mif/199258115.mif` 264 B, `mod/199258115/sa1g.mod` 23,08 MiB +
  `.sig` vazio, `games/sa1/` com 76 arquivos, paks de textura/som/prs/bgm/vídeo, `sa1_bin.pak` e
  `sa1_ovl.pak` novo de 249 overlays) e rodado direto do volume no zeebx com
  `--card0=/media/rafaelfrequiao/ZEEBO`: `zcard` logado, **0 `gdFsOpen MISS`**, **0 TRAP**,
  áudio ligado. Falta só o teste no console físico.

## Instrumentação de diagnóstico (19/12/2026)

Para provar no console físico o que o zeebx não mede, o port grava um log de eventos e medidas
em **`fs:/cardN/sa1_diag.log`** (raiz do volume escolhido por `zcard_pick()`, `N` = 0..7; é só
puxar o cartão/pendrive e ler o arquivo no PC). Se o firmware negar a escrita no volume, cai para
`udata/sa1_diag.log`. As mesmas linhas (até 500) saem por `DBGPRINTF` (serial do zeebx). O buffer
é descarregado a cada 5 s (`zdiag_tick`), ao fim do app e imediatamente em erro de MP3. A sonda
de escrita remove o arquivo `sa1_probe.tmp` ao final; o `sa1_diag.log` fica e acumula entre boots
(apague antes de um teste limpo).

No boot, o log traz `probe cardslot 0..7 ou -1`, `probe fs:/cardN/games/sa1/` (o diretório
escolhido) e `probe fs:/cardN/sa1_diag.log`; em `zdiag_probe` saem, para cada `N`, `getinfo
fs:/cardN/`, `sa1_ovl.pak at cardN` (presença do nosso arquivo), `free MB tot/free N` quando a
raiz responde, e a listagem `enumdir` de `IFILEMGR_EnumInit("fs:/", TRUE)` (nomes/atributos dos
diretórios de `fs:/`). Assim dá para ver se o pendrive USB sem SD virou `card0`, `card1` etc.

Formato: `<ms> <tag> <nome> a=<n> b=<n> c=<n> d=<n>` (ou `<ms> mp3 ...`), onde `<ms>` é
`GETUPTIMEMS()` (uptime do app). Campos por tag:

| tag | nome | a | b | c | d |
|---|---|---|---|---|---|
| `boot` | `logdest 1=card 2=udata` | destino | erro ao abrir no cartão | erro ao abrir em udata | 0 |
| `boot` | `free card slot MB tot/free` | retorno de `GetFreeSpaceEx` | total MB | livre MB | 0 |
| `boot` | `free local MB tot/free` | 0 | total MB | livre MB | 0 |
| `boot` | `ram livre/total/maior` | livre B | total B | maior bloco B | 0 |
| `probe` | `cardslot 0..7 ou -1` | slot escolhido | 0 | 0 | 0 |
| `probe` | `getinfo fs:/cardN/` | retorno `GetInfo` (0=SUCCESS) | tamanho ou `GetLastError` | 0 | 0 |
| `probe` | `sa1_ovl.pak at cardN N` | retorno `GetInfo` | tamanho | 0 | 0 |
| `probe` | `free MB tot/free N` | retorno `GetFreeSpaceEx` | total MB | livre MB | 0 |
| `enumdir` | nome do diretório em `fs:/` | atributos | tamanho | 0 | 0 |
| `probe` | `write card probe` | bytes escritos ou -1 | `GetInfo` após gravar | `Remove` | tamanho relido |
| `spd` | caminho | 1=cartão/pendrive, 0=local | bytes lidos (1 MiB) | ms | KB/s |
| `spderr` | caminho | src | erro de abertura | 0 | 0 |
| `pak` | nome do pak | 1=cartão, 0=local | bytes do pak | entradas | ms até montar índice |
| `miss` | nome | `GetInfo` no caminho do cartão | `GetLastError` | 0 | 0 |
| `sum` | `mem KB livre/tot/maior` etc. | ver nome | | | |
| `sum` | `flush last ms/bytes/count/max` | ms do flush anterior | bytes do flush anterior | nº acumulado de flushes | maior ms de um flush |
| `sum` | `flush total ms/bytes` | ms somados em todos os flushes | bytes somados | 0 | 0 |
| `boot` | `flush total ms/count/max/bytes` (no close) | ms acumulados | nº de flushes | maior ms | bytes acumulados |
| `mp3` | `filme`/`musica`/`loop` | `name=<mp3>` | `mode=file|buf` | `src=card|local` | `code=<AEE>`, `ms=<custo do start>`, `path=...` |
| `mp3done` | `name=` | moda/source/ms desde o `Play` até `ZMM_STATUS_DONE` | | | |
| `mp3err` | `notify`/... | `cmd` | `nStatus` | | |
| `init` | passo do boot (ver a seção do diag de 21/12) | retorno, quando houver | 0 | 0 | 0 |
| `egl` | passo de `sa1_egl_iniciar()` | nº do passo (1..15) | retorno/valor | valor | 0 |

`mp3` com `mode=file src=card path=fs:/card0/games/sa1/...` e `code=0` prova o streaming
`MMD_FILE_NAME` a partir do cartão; `mode=buf` é leitura para RAM (pak ou fallback). `sum` a cada
5 s traz leitura de paks e arquivos soltos por origem (local/cartão), pior leitura em ms, RAM
livre/total/maior bloco e contadores de MP3 (arquivo/buffer/cartão/local/erro/done).

Validação desta instrumentação no zeebx (volume FAT32 real): com `--card0`, `cardslot=0`,
`probe` dos 8 slots (card0 SUCCESS, 1..7 erro 1), `getinfo card event_adx.zva` 47343128,
`probe write card probe a=8 b=0 c=0 d=8`, `enumdir count=0` (o zeebx não lista diretórios na raiz),
10 paks com `a=1`, `mp3 filme name=sah448_6.mp3 mode=file src=card code=0
path=fs:/card0/games/sa1/sah448_6.mp3`, `0 gdFsOpen MISS` e `0 TRAP`. Com `--drive=card1=...`
(simulando pendrive que não cai no card0): `cardslot=1`, `zcard fs:/card1/games/sa1/ = 1`, log em
`fs:/card1/sa1_diag.log`, paks e mp3 com `fs:/card1/...`, também `0 MISS`/`0 TRAP`. Os `miss` de
`sa1_voice.pak`/`s_mot.PRS`/`movie.ovl` são sondas opcionais do jogo (o `GetInfo` devolve 1 nesses
casos). No zeebx as leituras de 1 MiB dão 0 ms (host), então `spd` só terá KB/s útil no console
físico.

## Build de diagnóstico com flush por linha (21/12/2026)

O primeiro log do console físico (build de 19/12) parou em `spderr local .mod`, no fim de
`zdiag_probe()`. Isso não localiza o travamento: `zdiag_probe()` termina com `zd_flush()`, e dali em
diante as linhas só saem do buffer de 2 KiB do `zd_commit()` quando ele enche, quando há erro de MP3
ou no `zdiag_tick()` de 5 s — tudo o que acontece entre o fim da sonda e o primeiro tique se perde
se o applet morre antes. Para separar isso foi criado o flag de build **`ZDIAGFLUSH=1`**
(`game.mk` e `Makefile` -> `-DZDIAG_EVFLUSH`), que faz `zd_commit()` chamar `zd_flush()` depois de
cada linha: o `sa1_diag.log` termina exatamente na última sonda executada.

Somado a isso, o boot ganhou sondas de passo (`tag` `init` em `app.c`, `tag` `egl` em
`platform/brew_egl.c`): `zfile_open`, `zdiag_probe`, `egl_iniciar ret`, `syTmrInit`,
`pdInitPeripheral`, `zstrip_gfx_init`, `zhud_init`, `zdc_selftest`, `zthreads_selftest`,
`zscene_gl_init`, `native_asm_init`, `zgame_start`, `zhid_open`, `SetTimer`, `iniciar completo`; e
os 15 passos de `sa1_egl_iniciar()` (`EGL_Init`, `GLES_Init`, `eglGetDisplay`, `eglInitialize`,
`eglChooseConfig`, `GetDeviceBitmap`, `QueryInterface DIB`, `eglCreateWindowSurface`,
`eglCreateContext`, `eglMakeCurrent`, `contexto ativo`, `GetDeviceInfo`, `swap_interval`,
`dynres cfg`, `Sa1Hello_Resize`), com `FALHOU no passo` no `goto falhou`. Os valores de retorno vão
em `a`/`b`/`c`. `eglGetError` não é usado: o `GL.c` do SDK40 que o define não entra no link do
applet (o símbolo não existe no `.elf`).

### Resultado no console físico (21/12/2026, ZeeLoader Direct com VFS)

O log do console passou por **todos os 15 passos do EGL** (`contexto ativo`, superfície 640x480,
`Sa1Hello_Resize`, `iniciar ok`) e terminou em `init egl_iniciar ret a=1` — o retorno TRUE chegou
ao applet, e a linha seguinte (`boot ram livre/total/maior`) nunca foi gravada. Ou seja, o
travamento está no intervalo entre o retorno de `sa1_egl_iniciar()` e a sonda de RAM, que são só
duas coisas: `GETRAMFREE(&total, &maior)` (`GET_HELPER()->GetRAMFree`, campo da tabela helper do
BREW) e o `DBGPRINTF` seguinte; depois vêm `syTmrInit()` e o resto. O v3 do diag põe sonda em cada
um desses passos, inclusive nos pares `in`/`out` de `syTmrInit`, `pdInitPeripheral`,
`zstrip_gfx_init`, `zhud_init`, `native_asm_init`, `zgame_start`, `zaudio_set_shell` e `zhid_open`,
e imprime o ponteiro da tabela helper e o do `GetRAMFree` (`init helper/GetRAMFREE ptr`) — se a
tabela do console não tiver esse campo, o ponteiro sai nulo/lixo e o log para entre `GetRAMFREE in`
e `GetRAMFREE out`.

### Maratona attract: tudo carrega, mas havia objetos de traço no build (21/12 23:00)

Rodada de 600 s no zeebx (`zeebx run build/zeebo/sa1g.mod --seconds=600`) para ver o boot
completo e as demos attract: `12.897` `SwapBuffers` (~21,5 q/s), boot → LOGO (165 ms) → MOVIE
(3,3 s a 115 s, FMV) → MENU → MENU_RUN → FIELD (`game_mode 5`, `demo attract 1`, estágio 7426) →
ACTION (estágio 1024) → FIELD (8448, estágio 8448) → ... → LOGO/ MENU de novo em 559 s; nenhum
erro de leitura (`sum open loc=378`), os 10 paks montados, os `init`/`egl` todos OK, RAM livre
60.659 KB estável. Das músicas, 11 `mp3 musica ... code=-4` = o fallback normal (o disco tem
`.adx`, não `.mp3`); `miss` só em opcionais (`movie.ovl`, `sa1vmu_*.bin`, `slh448_1.mp3`).

**Achado:** duas linhas `sa1z: trap trace_probe` e `sa1z: trap trace_probe_load` no log — o
`check.sh` conta `sa1z: trap ` e exige 0 (`GAME_TRAPS_MAX`). Causa: `build/zeebo/game/obj` tinha
`src/camera/camera.o`, `src/player/player.o`, `src/system/pad.o` e `src/collision/polygon.o` de
**14/12 20:55–20:58**, compilados com `TRACE=1` (`-DSA1_TRACE`) nas rodadas das demos; o `.mod`
levou as sondas de traço dentro, e como `ports/trace/sa1_trace.c` não entra no build normal, os
símbolos `trace_probe`/`trace_probe_load` ficaram indefinidos e viraram armadilha (`ztraps.c`).
Corrigido apagando os quatro `.o` (e o `ztraps.o`/`ztraps.c`), refazendo `make -f game.mk mod`
com as mesmas flags; `ztraps.c` não lista mais `trace_probe` e a maratona de 150 s ficou com
**0 armadilhas** (`4.360` SwapBuffers, mesmo caminho LOGO→MOVIE→MENU→FIELD demo 1).

**Lição:** o `Makefile`/`game.mk` não rastreiam *flags*: mudar `TRACE`, `ZDIAGFLUSH`, `ZFLOATS`,
`ZRZ` etc. exige apagar os objetos afetados (`rm` dos `.o` ou `make clean`); senão o `.mod` sai
misturando builds (foi assim que sondas de traço entraram num build "normal").

Build de investigação: `ZMAT=2 ZFMA=1 ZEXACT=2 ZFLOATS=1 ZRZ=2 AUDIO=1 ZDIAGFLUSH=1
OPT='-O2 -fno-tree-vectorize'`. O applet precisa ser refeito (`make -f Makefile AUDIO=1
ZDIAGFLUSH=1`) porque o `Makefile` não rastreia flags: apague `build/zeebo/{app,zfile,
platform-brew_egl}.o` antes. O `gen_ovl`/`elf2mod` muda o `zovl_build_stamp` (0x81d24a76 em 16:46;
0xcaebce0b em 20:24 do mesmo dia), então `sa1_ovl.pak` tem de ser regerado do mesmo build
(`pack_enand.py --sync-code` só serve com `--layout unified`; o pacote do cartão usa o layout
dividido). Validado no zeebx: 253 `SwapBuffers` em 6 s, `0 TRAP`, e o log mostra os 15 passos de
`egl` e todos os `init` até `iniciar completo`.

## Pendências / não verificado

- **`.mif` novo no console físico (19/12/2026)**: no primeiro teste físico o SD passou no
  `Field Test > SD Test`, o ZeeUtils gravou `61s.dat`, o Memory Copy rodou (sem a demora estimada
  de ~5 min) mas o applet **não apareceu no Appmgr** (a Z-Wheel nunca mostra apps de terceiros,
  só os cadastrados em `tt_game_info`). O `.mif` daquele cartão era o mínimo de 80 B; depois foi
  gerado o de 264 B do template zsdk, que também não resolveu. `gen_mif.py` agora emite o layout
  do Zeebo Backup v0.12 (13.396 B, título id 20, ícones 21/23, privilégios `0xFFFF`, deps
  `0x0101414E`). **Falta repetir o Memory Copy no console com o MIF novo (no cartão de teste:
  `mif/sa1g.mif` + `mod/sa1g/sa1g.mod`; no pacote do `pack_enand`: `mif/199258115.mif`) e ver se
  “Sonic Adventure” aparece no Appmgr**; se ainda não aparecer, conferir se o
  Memory Copy gravou mesmo (espaço livre da eNAND cai ~23 MiB no ZeeUtils) e, se preciso, ler
  `fs:/lctsys/sdautocopy.log` por DIAG ou usar o backup do Zeebo Backup para inspecionar `mif/` e
  `mod/` instalados.
- **Escopo do `CARD0_ACCESS`**: a ROM só tem um literal de ACL `0x0101414E = r / rw :/card0`; não
  achei class ID de `card1..card7`. Pode ser que o applet só enxergue `fs:/card0/` e que o
  pendrive USB só funcione se o firmware o montar como `card0` (o ZeeUtils também só tem literais
  `fs:/card0/`, apesar de oferecer backup USB — indício de que a mídia externa ativa aparece em
  `card0`). O probe loga `getinfo fs:/card1..7/`, `sa1_ovl.pak at cardN` e `enumdir` para decidir.
- **Memory Copy só lê `fs:/card0/`**: os caminhos do EMAPPLET são fixos `fs:/card0/mif`,
  `fs:/card0/mod`, `fs:/card0/lctsys`. Com pendrive USB no lugar do SD, a instalação via
  Memory Copy só funciona se o pendrive for montado como `card0`; senão precisa de SD ou outra via.
- **Build instalada não é a release normal**: usa as flags da árvore `ZMAT=2 ZFMA=1 ZEXACT=2
  ZFLOATS=1 ZRZ=2 AUDIO=1` (o `.build_manifest` passou a registrar `ZDIAGFLUSH`, `ZFLOATS` e `ZRZ`
  em `tools/build.sh`, 21/12/2026; até então não registrava); `hash_ref`/`check.sh`
  de release normal não foram rodados.
- **Console físico**: ler `fs:/cardN/games/sa1/` de um applet real (dependência + privs no `.mif`),
  streaming `MMD_FILE_NAME` de `fs:/cardN/games/sa1/*.mp3` e a velocidade do cartão/pendrive
  (vs eNAND). O zeebx não valida o ACL nem o custo do SD/USB real.
- **Pendrive USB**: `fs_hotplug_usb.c` existe e o ZeeUtils v1.0 suporta o primeiro pendrive USB
  (FAT32/MBR, mais lento que o SD), mas nenhum teste de hardware neste projeto confirmou em qual
  `fs:/cardN` ele aparece nem se o applet com `CARD0_ACCESS` o lê.
- **Z-Wheel**: abrir o jogo pela Z-Wheel ainda copia ~23 MiB para a NAND (cabe nos 30–60 MB, mas é
  risco se vazar); o caminho seguro é abrir pelo BREW Appmgr (`FIRSTAPP:0` no `flixfile.dat`, que
  o ZeeUtils v1.0 troca). O cadastro em `tt_game_info`/`minmemnode.dat` não foi gerado por script.
