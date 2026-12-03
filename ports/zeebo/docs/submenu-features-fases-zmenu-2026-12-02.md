# Auditoria Módulo a Módulo e Projeto do Sub-Menu de Features (`zmenu` `L+R+Baixo`)

Data: 2026-12-02 (`T26`)
Fontes primárias auditadas:
- Todos os `41` diretórios em `modules/` (`adv00..adv03`, `stg00..stg10`, `stg12`, `b_*`, `minicart`, `sboard`, `shooting`, `al_*`)
- Efeitos e acompanhantes globais em `src/effect/`, `src/collision/ground.c`, `src/object/ring.c`, `src/animal/animal.c`, `src/player/{npc.c,amy_bird.c,effects.c}`
- Menu ao vivo atual em `ports/zeebo/zhud.c:1657-2216` (`udata/gfx.cfg`)
- Telemetria real medida em `Sonic Adventure 1 (Zeebo eNAND).log` (`689,3 s`, `20.592` quadros)

---

## 1. Por que um Sub-Menu no `zmenu` (`L+R+Baixo`) é necessário e como encaixa

1. **Limite geométrico da tela `640x480` em `ports/zeebo/zhud.c:2149-2205`:**
   - O painel atual tem `h = 468 px` (`23 px` cabeçalho + `32 px` rodapé = `413 px` úteis) e já desenha `ZM_ROWS = 22` linhas × `17 px` = `374 px`.
   - Cabe exatamente **1 linha adicional** na página principal (`EFEITOS DE FASE / CPU   < ABRIR SUB-MENU (A) >`) antes de `SALVAR E FECHAR` (ou alternância direta de aba com `L`/`R` no menu aberto), abrindo a **Página 2 (`menu_page = 1`)** com folga para até `20` linhas e `[ < VOLTAR AO MENU PRINCIPAL ]`.
2. **Persistência unificada em `udata/gfx.cfg`:**
   - As novas chaves entram no mesmo `udata/gfx.cfg` (~220 B no total, muito abaixo da cota de `64 KB` de `udata/` no hardware Zeebo), aplicadas ao vivo sem reset (`zstrip_gfx_apply`).
3. **Regra obrigatória de determinismo (`demo_playing`):**
   - Qualquer consulta `zfeat_mode(id)` deve retornar o padrão Dreamcast (`ON` / `COMPLETA`) sempre que `demo_playing != 0` ou `event_in_control() != 0`, garantindo **`hash_ref: IGUAL`** nas demos de attract e zero interferência em cutscenes.

---

## 2. Os 8 Toggles Propostos para o Sub-Menu `EFEITOS DE FASE & CPU`

No topo do sub-menu entra um seletor rápido de perfil de features (`< TUDO DC | RECOMENDADO ZEEBO | MAX FPS | PERSONALIZADO >`) seguido de 8 chaves granulares compreensíveis pelo usuário:

| # | Chave `gfx.cfg` | Rótulo no `zmenu` | Opções (`< ... >`) | Ganho principal |
|---|---|---|---|---|
| 1 | `footprints=` | `PEGADAS E TRILHAS` | `ON (DC)` / `SO PLAYER 1` / `OFF` | **Alto (CPU + Draw):** corta `stg01:footprints_run` (`#4` global: `13.797 ms` self / `23.253 ms` incl), trilhas de neve (`stg08`) e areia (`sboard`). |
| 2 | `partner_ai=` | `IA PARCEIRO (TAILS)` | `COMPLETA (DC)` / `LEVE FORA TELA` / `OFF SOLO` | **Altíssimo (CPU):** `tails_step` custa `54.098 ms` self (`1,735 ms/call` > `sonic_step` `1,664 ms/call`, ~34% das tasks!). Reativa se porta B apertar Start ou em evento. |
| 3 | `flora_fauna=` | `FAUNA E VEGETACAO` | `ON (DC)` / `ESTATICO` / `OFF` | **Médio/Alto (CPU + Tasks):** corta `beach_bkusa_step` (`110.388` calls / `7.697 ms` incl), borboletas, gaivotas, cardumes de aquário, morcegos, moscas, águas-vivas, pássaro da Amy. |
| 4 | `weather=` | `CLIMA E PARTICULAS` | `ON (DC)` / `METADE` / `OFF` | **Médio (CPU + Fillrate):** chuva (`b_chaos0`), nevasca (`stg08`/`b_chaos6`), folhas ao vento (`stg02`/`adv02`), gotas/spray (`stg09`), fumaça contínua (`stg05`/`stg10`/`stg12`/`adv03`), confete (`al_race`). |
| 5 | `crowds=` | `MULTIDAO E TRAFEGO HUB` | `ON (DC)` / `METADE` / `OFF` | **Médio (CPU + Skinning nos Hubs):** suprime/reduz **apenas** os pedestres de rota (`crowd_route_create`/`walker_step` dentro de `adv00`/`adv02`/`adv03/crowd.c`, preservando `*_messages_load` + cidadãos fixos de dica `crowd_person_init` + cameos `people.c`) e o tráfego de `adv00/traffic.c`. |
| 6 | `mirrors_water=` | `ESPELHOS E ONDAS CPU` | `ON (DC)` / `SIMPLES` / `OFF` | **Alto em picos locais:** espelhos de `stg03/mirror.c` (redesenham player + anéis 2x em Twinkle Park Act 2) e malhas de água deformadas por vértice na CPU (`stg01/sea.c`, `b_chaos4/swamp.c`). |
| 7 | `shadows=` | `SOMBRAS PROJETADAS` | `ON (DC)` / `SO PLAYER` / `OFF` | **Médio (CPU raycast + Draw):** sombras de anéis (`ring.c:267`), animais (`animal.c`), pedestres (`adv*/shadow.c`) e inimigos (`shadow_draw_placed`). |
| 8 | `fx_glare=` | `FLARES, POEIRA E FAISCAS` | `ON (DC)` / `LEVE` / `OFF` | **Baixo/Médio (Projeção 2D + Blend):** lens flares multi-ghost (`lens.c`/`flare.c`/`glare.c`), 34 lâmpadas pulsantes (`adv0130/hall_lights.c`), poeira/faíscas decorativas (`dust.c`/`spark.c`). |

---

## 3. Auditoria Detalhada Módulo a Módulo (O que PODE desligar vs O que NÃO PODE tocar)

### 3.1. Fases de Ação (`stg00` a `stg12`)

- **`stg01` — Emerald Coast (`56` arquivos):**
  - **Desligável:**
    - `footprints.c` (`O ASIATO`, `footprints_run` — **#4 CPU global**, `13.797 ms` self / `23.253 ms` incl; 100% cosmético) -> `footprints`
    - `plants.c` (`O MKUSA`, `O BKUSA` grama oscilante = `110.388` chamadas / `7.697 ms` incl, e `O K2` `beach_butterfly_step` borboletas; `NO-COL`) -> `flora_fauna`
    - `seagull.c` (`O KAMOME` / `O KAMOMEL` gaivotas voando em círculos; `NO-COL`) -> `flora_fauna`
    - `school.c` (`O SAKANA8K` cardume decorativo em tanque; `NO-COL`) -> `flora_fauna`
    - `grass.c` (`O GRASA..D`), `coral.c` (`O CORA/B`), `spray.c` (gotas do golfinho) -> `flora_fauna` / `weather`
    - `sea.c` (`beach_sea_init` em Act 0: grade de pontos deformada por ripples na CPU; `NO-COL` — modo `SIMPLES` mantém superfície plana sem loop por vértice) -> `mirrors_water`
  - **NÃO desligar (gameplay):** `fish.c` (peixes pescáveis da campanha do Big!), `wind.c` (`O BEWIND` vento ascendente que levanta o jogador), `bridge.c`, `pier.c` / `orca.c`, `bobbing_rock.c` (`O IWA` plataforma), `palms.c` (troncos sólidos).

- **`stg02` — Windy Valley (`40` arquivos):**
  - **Desligável:**
    - `wind.c` (**somente** o objeto `B LEAF` e as tasks `leaf_blown_step` / `leaf_rise_step`) + `wind_path.c` (**somente** `windy_path_leaf_step`) -> `weather`
    - `dandelion.c` (`O_TANPOPO` sementes voando, `O POPO`, `O HANAA`; `NO-COL`) -> `flora_fauna`
    - `eagle.c` (`O WASI` águia decorativa; `NO-COL`), `grass.c` (`O GRASS`), `tree.c` (`O TREEM` loop de ação sem colisão) -> `flora_fauna`
    - `swirl.c` (`O SETIFF` redemoinho cosmético de detritos) e `debris.c` (`windy_tornado_debris_step` no fundo do tornado; `NO-COL`) -> `weather`
  - **NÃO desligar (gameplay):** `PU WIND` e `WC WIND` dentro de `wind.c` e o caminho principal de `wind_path.c` (carregam o jogador pelo ar!), `bridge.c`, `rope_bridge.c`, `trampoline.c`, `rotors.c`.

- **`stg03` — Twinkle Park (`50` arquivos):**
  - **Desligável:**
    - `mirror.c` (`reflect_player_step` no Act 2: redesenha o personagem e os `O TP RING` espelhados para cada espelho; `NO-COL`) + passagem de reflexo em `tp_ring.c` -> `mirrors_water`
    - `pirates.c` (`O PIRATES` barcos decorativos ao fundo; `NO-COL`), `rocket.c` (`O ROCKET`), `planets.c` (`O PLANET 1..3` sem colisão), `panel.c` (glow pulsante) -> `fx_glare` / `flora_fauna`
  - **NÃO desligar (gameplay):** `tp_ring.c` (o anel real coletável deve continuar ativo; desligar só a cópia refletida!), `cart.c`, `coaster.c`, `bowling.c`, `platforms.c`, `go_round.c`, `satellite.c`.

- **`stg04` — Speed Highway (`61` arquivos):**
  - **Desligável:**
    - `spotlight.c` (holofote cosmético que segue acima do player; `NO-COL`), glows de `lamp.c` / `lamp_a.c` / `corner_light.c` / `antenna.c` / `searchlight.c`, `neon.c` (`O NEON1..4`), `barrier.c` (pisca-pisca) -> `fx_glare`
    - `missile.c` (foguete estático decorativo soltando vapor; `NO-COL`), `paternoster.c` (`O EV` carros de elevador decorativos sem colisão; `NO-COL`), `street_plant_2.c` -> `weather` / `flora_fauna`
  - **NÃO desligar (gameplay):** `traffic.c` (no Act 2 os 9 carros têm `COLLISION_OBJECT` e são obstáculos reais da rua!), `fountain.c` (joga o player para o alto), `crane.c` / `platform.c` / `turn_platform.c`, `tank.c` / `billboard.c` (alvos do Knuckles), `cone.c` / `hydrant.c` / `bell.c` (dão anéis/pontos).

- **`stg05` — Red Mountain (`64` arquivos):**
  - **Desligável:**
    - `bat.c` (`O Bat` morcegos de caverna; `NO-COL`) e `spider.c` (`Mtn SpiderA/B` aranhas decorativas; `NO-COL`, diferentes dos inimigos reais!) -> `flora_fauna`
    - `grass.c` (`O MT KUSA` grama oscilante; `NO-COL`), `cobweb.c` (`o_komokosu`), `prisoner.c` (`Syuujin` nas celas; `NO-COL`) -> `flora_fauna`
    - `puff.c` (`puff_smoke_step`, `puff_dark_smoke_step` — 4 grupos de sprites de fumaça/chama), poeira por passo de `vent.c` (`O VENT`) e `gear.c` (`O GEAR`), `dust_line.c`, `hover_dust.c` -> `weather` / `fx_glare`
    - Glows de `lamps.c` -> `fx_glare`
  - **NÃO desligar (gameplay):** `lava.c` / `lava_control.c`, `erupt.c` (pedras que machucam), `flame_skull.c` (`o_honoo` chamas que machucam), `break_step*.c`, `rock_burst.c`, `pulley.c`, `propeller.c` (plataforma), `mountain.c` (updraft do Act 2).

- **`stg06` — Sky Deck (`57` arquivos):**
  - **Desligável:**
    - `sparks.c` (lotes de faíscas cosméticas de explosões; `NO-COL`), partículas de fumaça em `debris.c` (`whirl_start`), bandas visuais de vento em `wind.c` (**somente** os modelos visuais das rajadas, mantendo a força de vento na física do estágio!), `machines.c` (`O MEKA`/`O TUTU` decorativos; `NO-COL`) -> `weather` / `fx_glare`
  - **NÃO desligar (gameplay):** a gravidade/inclinação e força de vento de `sky_deck.c` / `wind.c`, `cannon_*.c` / `shell.c` / `shots.c`, `hatch.c`, `lever.c`, `crane.c`, `escalator.c`, `rane.c`, `talap_*.c`, `connect_0.c`.

- **`stg07` — Lost World (`48` arquivos):**
  - **Desligável:**
    - `grass.c` (`KusaA..C` tufos que balançam e `grass_leaf_step` folhas soltas) -> `flora_fauna`
    - `fire.c` (`O FIRE` chamas puramente decorativas em tochas; `NO-COL`), `tap.c` / `tap_water.c` (textura deslizante), `textures.c` (ciclo de textura de água se `mirrors_water=OFF`), `light.c` (glows) -> `weather` / `mirrors_water` / `fx_glare`
  - **NÃO desligar (gameplay):** **`mirror.c` (`O RMIRROR` em Lost World Act 1 é o puzzle obrigatório de iluminar a sala escura — NUNCA incluir em `mirrors_water`!)**, `water_surface.c` (`O Suimen` nível da água controlado por switches), `boulder.c`, `snake.c` (plataformas na água), `gravity_panel.c`, `burning_bow.c`.

- **`stg08` — Ice Cap (`62` arquivos):**
  - **Desligável:**
    - `snow_trail.c` (`trail_step` tiras de rastro na neve + `flake_step` flocos da prancha + emissor; `NO-COL`) -> `footprints`
    - `snowfall.c` (`O Dd` neve caindo ao redor do jogador no snowboard; `NO-COL`), `jet_smoke.c`, `snow_burst.c`, `streaks.c`, `splash.c` (`icecap_splash_step`) -> `weather`
    - `water_weeds.c` (`O MizukusaA/B` algas; `NO-COL`), `hot_air_balloon.c` (`O BALLOON1..4`; `NO-COL`), `windmill.c` (`O FUUSYA1`; `NO-COL`), `yura_yura.c` (animação de textura de neve) -> `flora_fauna` / `mirrors_water`
  - **NÃO desligar (gameplay):** `avalanche.c` / `snow_slide.c` (avalanches que perseguem o Sonic!), `icicle.c` / `big_icicle.c`, `ice.c` / `ice_bar*.c`, `snow_board.c`, `gates.c` (combos do snowboard), `snowman.c`.

- **`stg09` — Casinopolis (`106` arquivos):**
  - **Desligável:**
    - `flies.c` (`O HAE` enxames de moscas no depósito de lixo que fogem do player e da câmera; `635 L`, `NO-COL`) -> `flora_fauna`
    - `water_drop.c` (`535 L`) + `water_drops.c` (`O SUITEKI`) + `water_smoke.c` + `water_spray.c` (`O WSR`) + `water_spray2.c` (`O WSR2`) (gotas e névoas d'água nos esgotos/banheiros; todos `NO-COL`) -> `weather`
    - `cannon.c` (`HoudaiL/R` canhões de confete cosmético nas mesas; `NO-COL`), `neon.c`, `neon_sign.c`, `table_neon.c`, `big_star.c`, `decor_arrow.c`, `tanemono.c`, `land_anim.c` -> `weather` / `fx_glare`
  - **NÃO desligar (gameplay):** `fan.c` (`O FANFAN` coluna de ar que levanta o player!), `mud.c` / `shower.c`, `pinball.c` / `flipper.c` / `bumper.c` / `cards.c` / `roll.c` / `stopper.c` / `sling.c`, `gold.c` / `sonic_statue.c`, `hand.c`.

- **`stg10` — Final Egg (`81` arquivos):**
  - **Desligável:**
    - `puff.c` (partículas de fumaça), `debris.c` (estilhaços cosméticos), `lamp.c` (`O Pin Lamp` / `O Side Lamp` glares giratórios; `NO-COL`), `blue_light.c` (`NO-COL`), `light1.c` (`NO-COL`), `egg_sign.c` (letreiro piscando; `NO-COL`), `pursuit_camera.c` / `light_camera.c` (câmeras decorativas de parede que giram olhando pro player; `NO-COL`), `texture.c` (`final_texture_step`) -> `weather` / `fx_glare`
  - **NÃO desligar (gameplay):** `updraft.c` (`O Fun` ventilador que levanta o player), `conveyor_belt.c` / `conveyor_stop.c`, `gacha_machine.c` / `gacha_robot.c`, `target.c`, `discharge_lamp.c`, `side_arm.c` / `up_arm.c`, `robo_wall.c` / `robo_shutter.c` / `zero_box.c`.

- **`stg12` — Hot Shelter (`119` arquivos):**
  - **Desligável:**
    - `jellyfish.c` (`O KURAGE` águas-vivas nadando nos tanques e fugindo do player; `626 L`, `NO-COL`) -> `flora_fauna`
    - `chimney.c` (`O ENTOTSU` chaminé soltando fumaça a cada 4 passos; `NO-COL`), `water_column.c` (respingos), `dam_spill.c` / `waterfall.c` (efeitos extras de espuma) -> `weather`
    - `blue_light.c`, `glow.c`, `light_2.c`, `light_3.c`, `light_4.c` (animação de 200 frames por passo!), `lighting.c`, `propeller.c` (hélice decorativa `NO-COL`), `computer.c` (`NO-COL`), `dryer.c` (`NO-COL`) -> `fx_glare`
  - **NÃO desligar (gameplay):** `water.c` / `upper_water.c` / `lower_water.c` / `deep_water.c` / `water_surface.c` / `plug.c` / `dam.c` / `floats.c` (nível de água, natação e pesca do Big!), `spark.c` (`O BIRIBIRI` choque que machuca!), `gear_1..6.c` (carregam o player!), `turntable.c`, `crane.c`, `cargo_*.c`, `handle*.c`.

---

### 3.2. Adventure Fields (`adv00`..`adv03`), Chefes (`b_*`) e Subgames

- **`adv00` — Station Square (`111` arquivos):**
  - **Desligável:**
    - `crowd.c` (`1.726 L` — **apenas os pedestres de rota** `crowd_route_create` / `route_fill` / `walker_step` com `start.row = spec->row + field_messages.people`!) -> `crowds`
    - `traffic.c` (`1.182 L`, `traffic_init`: carros nas ruas dos atos Office e Station; preservar `FLAG_TRAFFIC` se suprimidos em `OFF`) -> `crowds`
    - `shadow.c` (sombras sob NPCs e pedestres) -> `shadows`
    - `casino_ornament.c` (`495 L`, texturas/luzes noturnas do cassino), `land_anim.c`, `kart_sign.c`, `twinkle_sign.c` -> `fx_glare` / `mirrors_water`
  - **NÃO desligar:** **em `crowd.c`, manter obrigatoriamente `station_square_messages_load()` (`loader_read_file(..., &field_messages)` + `script_set_lines_table` — alimenta também as esferas da Tikal!) e `crowd_person_init()` (`work->row < field_messages.people` — cidadãos fixos que dão dicas de história!)**, além de `people.c` (cameos dos protagonistas), `barricade.c`, `office_barricade.c`, `ice_stone.c`, `employee_card.c`, `kart_pass.c`, `eggs.c`, `key_block.c`, `parked_car.c` (`O ROTYU` carro que o Big levanta para abrir o esgoto!), `train.c`, `boat.c`, todas as portas/elevadores/`scene_change.c`.

- **`adv0100` / `adv0130` / `adv01obj` — Egg Carrier Externo e Interno (`98` arquivos):**
  - **Desligável:**
    - `adv01obj/puff.c` (sprites de neve/nuvem) + nuvens de convés em `adv0100/sky.c` + `adv0100/back_fire.c` + `adv0100/lightning.c` (relâmpagos decorativos nas nuvens; `642 L`, `NO-COL`) -> `weather`
    - `adv0130/hall_lights.c` (`egg_carrier_hall_lights_step`: 34 sprites de brilho pulsando juntos no corredor interno; `NO-COL`), `adv0100/propeller.c` (`NO-COL`) -> `fx_glare`
  - **NÃO desligar:** `adv0100/search_light.c` (pode interagir), `people.c`, `monorail.c`, `cannon.c`, `mast.c`, `side_lift.c`, `egg_lift.c`, `tarai.c`, `mole.c`, `pool_water.c`.

- **`adv02` — Mystic Ruins (`91` arquivos):**
  - **Desligável:**
    - `crowd.c` (`1.363 L` — **apenas os caminhantes de rota** `crowd_route_create`/`walker_step`, mantendo `mystic_ruins_messages_load` e os cidadãos fixos `crowd_person_init` com `work->row < field_messages.people`!) -> `crowds`
    - `butterfly.c` (`375 L`, `O BUTTERFLY` 4 tipos voando; `NO-COL`) e `grass.c` (`O GRASS` / `O BIG GRASS` arbustos que mexem; `NO-COL`) -> `flora_fauna`
    - `windy.c` (**somente** `windy_leaf_2_step` e `windy_debris_step` folhas/detritos do redemoinho; mantendo `O CHG WINDY` / `O CHG CAVE` que transportam Sonic para Windy Valley/Ice Cap!) -> `weather`
    - `shadow.c` -> `shadows`
  - **NÃO desligar:** `people.c` + cidadãos fixos/tabela de `crowd.c`, `handy_key.c`, `lock.c`, `dig_place_*.c`, `monkey_cage.c`, `sand_switch.c`/`sand_entry.c`, `train.c`, `raft.c`, `truck.c`, `island_land.c`.

- **`adv03` — Past (`47` arquivos):**
  - **Desligável:**
    - `crowd.c` (`1.650 L` — **apenas os equidnas de rota** `route_step`/`walker_step`, mantendo `past_messages_load` e os equidnas fixos `work->row < field_messages.people`!) -> `crowds`
    - `plants.c` (`O SHIDA` / `O SOTETSU` samambaias oscilando), `shadow.c` -> `flora_fauna` / `shadows`
    - `fire_smoke.c` (`O FIRESMOKE`), `burning.c` (`O BURNING`), `fire.c` (`O FIRE`), panlight de `knuckles_lamp.c` (no ato do incêndio, modo `METADE` reduz a taxa de puffs sem apagar a cena do incêndio!) -> `weather` / `fx_glare`
  - **NÃO desligar:** `people.c` (Tikal, Pachacamac, Chao), `scene_change.c`.

- **Chefes (`b_chaos0..7`, `b_e101*`, `b_egm1..3`, `b_robo`) e Subgames (`sboard`, `shooting`, `minicart`, `al_*`):**
  - **Desligável:**
    - `b_chaos0/rain.c` (`rain_step` / `rain_drop_step` — gotas de chuva com 2 raycasts; `NO-COL`) e `b_chaos0/grass.c` -> `weather` / `flora_fauna`
    - `b_chaos2/chandelier.c` (sombra + lens flare dos lustres) e `b_chaos2/beads.c` / `trail.c` -> `shadows` / `fx_glare`
    - `b_chaos4/swamp.c` (deformação por vértice das ondas do pântano em `SIMPLES`) -> `mirrors_water`
    - `b_chaos6/snow.c`, `smoke.c`, `debris.c` (`NO-COL`) -> `weather`
    - `b_egm1/ground.c` (`dust_ring_step`, `clod_step` torrões cosméticos) e `b_egm2/ornament.c` (`451 L`, `O KAZARI` letreiro com 10 lâmpadas; `NO-COL`) -> `fx_glare`
    - `sboard/sand.c` + `sand_smoke.c` -> `footprints` / `weather`
    - `shooting/streaks.c` (`shooting_streaks_step` riscos de nuvem passando pela câmera em Sky Chase; `NO-COL`) -> `weather`
    - `minicart/planets.c` + `rocket.c` + `ship.c` (cenário animado distante sem colisão em Twinkle Circuit) -> `flora_fauna`
    - `al_garden00/fountain.c`, `al_main/sparkle.c`, `al_race/{butterfly.c,confetti.c,streamer.c,spray.c,flower.c}` -> `weather` / `flora_fauna` / `fx_glare`

---

## 4. Armadilhas Críticas Documentadas para a Implementação

1. **`shadow_draw()` (`src/collision/ground.c:366`) NÃO pode retornar `0.0F` quando `shadows=OFF`:**
   - Inimigos e personagens (`src/player/e102.c:1110`, `src/enemy/saru.c:2325`, `robo.c:1161`, `charger.c:82`, `leon.c:1542`, `uni.c:1512`) usam o valor retornado `Float ground = shadow_draw(work, scale)` para posicionar a própria altura física `work->pos.y`!
   - **Regra:** `shadows=OFF` / `SO PLAYER` deve apenas pular a submissão gráfica em `shadow_draw_placed()`, `shadow_draw_at()`, `shadow_draw_at_height()` (`ring.c:267`) e `adv*/shadow.c`, mantendo intacto o cálculo de `ground` quando o chamador usa o retorno.
2. **Separar emissores cosméticos da mecânica que divide o mesmo `.c`:**
   - Em `stg02/wind.c` e `adv02/windy.c`: desligar **somente** as folhas/detritos (`B LEAF`, `leaf_*_step`, `windy_leaf_2_step`, `windy_debris_step`), **nunca** `PU WIND`, `WC WIND` ou `O CHG WINDY`.
   - Em `stg03/tp_ring.c`: desligar **somente** o redesenho refletido no espelho, **nunca** o anel coletável.
   - Em `stg07/mirror.c` (Lost World): **nunca** ligar ao toggle `mirrors_water` (é puzzle de luz obrigatório, não espelho cosmético).
   - Em `stg01/fish.c` vs `stg01/school.c`: desligar apenas `school.c` (`O SAKANA8K` cardume decorativo), **nunca** `fish.c` (pesca do Big).
   - Em `adv00`/`adv02`/`adv03/crowd.c`: **`crowd.c` é quem carrega `field_messages` (`*_mes_*.bin`) e chama `script_set_lines_table(field_messages.table)` (usado também pelas esferas da Tikal!) além de instanciar os cidadãos fixos de dica (`crowd_person_init`, `work->row < field_messages.people`)** — enquanto `people.c` cuida dos cameos dos protagonistas. Logo, `crowds=METADE|OFF` deve desligar/reduzir **somente os caminhantes de rota** (`crowd_route_create` / `route_fill` / `walker_step`, `start.row = spec->row + field_messages.people`), mantendo `*_messages_load`, `crowd_person_init` e `people.c` 100% ativos.
   - Em `adv00/traffic.c` vs `stg04/traffic.c`: desligar apenas os carros de rua do hub Station Square (`adv00/traffic.c`, preservando `FLAG_TRAFFIC`), nunca `stg04/traffic.c` (obstáculos reais de Speed Highway Act 2) nem `adv00/parked_car.c` (`O ROTYU` do esgoto).
3. **Preservação de `hash_ref` e saves:**
   - Todos os hooks consultam um único helper inline `zfeat_active()` que força o modo Dreamcast padrão enquanto `demo_playing != 0`.
