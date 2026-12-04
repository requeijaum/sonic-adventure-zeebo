# Checklist — passe no Zeebo físico

Roteiro para o Rafael rodar o port no aparelho e voltar com evidência, não com impressão. Nada aqui foi executado no console até agora: o port só foi testado no `zeebx`. Cada item diz o que anotar e o que conta como falha.

## 0. Antes de ligar

- [ ] Gerar a build com `AUDIO=1` (`env -u DEBUG_TITLE AUDIO=1 ports/zeebo/tools/build.sh`). O padrão cru do `Makefile` é `AUDIO=0`.
- [ ] Conferir `build/zeebo/.build_manifest` (gravado por `build.sh` via `ports/zeebo/tools/build_manifest.py`): `audio no modulo: ligado`, uma única linha de carimbos de overlay (sem `MISTURADOS`) e os SHA-256 que serão copiados. Colar o manifesto inteiro no registro do teste.
- [ ] Instalar módulo, overlays, `.ztx` e paks **do mesmo build**. Não misturar `sa1n.mod` de um build com `*.ovl` de outro: o jogo recusa overlays com `zovl_build_stamp` diferente (`ERRO build_stamp divergente`).
- [ ] Fazer backup do `udata/` do aparelho (saves e `gfx.cfg`). Não tocar no pacote alpha existente (`~/SA1-Zeebo-alpha-20261125-3cde956.7z`).
- [ ] Anotar: modelo do console, versão do firmware (`1.1.2_APPS.bin` ou outra), origem do cartão/eNAND, layout instalado (solto ou `pack_enand.py`).

## 1. Memória (a pendência mais importante)

O orçamento de 32 MB do heap vem de documentação e de subtração, não de medição no SA1. O port já registra a RAM:

- no boot: `sa1z: ram livre=<B> total=<B> maior bloco=<B>`;
- a cada janela do profiler: `mem livre KB`, `mem minimo livre KB`, `mem maior bloco KB`.

Para capturar sem esgotar a cota de 64 KB de `udata/`, ligar `prof=1L` em `udata/gfx.cfg` (grava `udata/tprof.log`) apenas durante o teste e voltar para `prof=0` depois.

- [ ] Registrar `livre`, `total` e `maior bloco` no boot.
- [ ] Repetir em: título, menu principal, uma fase 3D (ex.: Emerald Coast), um campo de aventura (Station Square), Chao Garden, um chefe e a volta ao menu.
- [ ] Anotar o `mínimo livre` ao fim de cada sessão de 10 minutos.
- **Falha:** qualquer `MALLOC` nulo, `maior bloco` menor que o maior upload de textura da cena, ou `mínimo livre` perto de zero.

## 2. Áudio

- [ ] Confirmar na tela do log que o módulo anuncia `sa1z: audio ligado`.
- [ ] BGM com intro e laço (`mainthem`, `ecoast1`), voz em cena de história, efeitos durante a fase, FMV de abertura. Anotar se há corte, silêncio, estalo ou desvio de sincronismo.
- [ ] Voz e BGM simultâneas durante uma cena longa (há um limite de objetos `IMedia` ao mesmo tempo; ver `zaudio.c`).
- **Falha:** silêncio persistente, travamento ao trocar de faixa, ou queda de quadros ao entrar voz.

## 3. Localização

- [ ] `lang=pt`: diálogo de NPC curto, de três linhas e de quatro ou mais linhas. Usar `python3 ports/zeebo/tools/audit_ptbr_lines.py` para escolher falas reais (a lista dá o hash e o texto).
- [ ] Anotar, para cada fala: tela, texto exibido, se alguma linha foi cortada, se há glifo errado (`º`, acentos).
- [ ] `lang=en` e `lang=es`: título, menu, pause.
- [ ] Texturas: `textures=pt|en|jp` no `gfx.cfg`. Verificar título (deve aparecer o logo e o "Press Start"), seleção de arquivo, pause, cartão de missão, tutoriais, Chao e placares.
- **Falha:** retângulo cinza no lugar do logo, botões do pause sumidos, texto cortado.

## 4. Persistência

- [ ] Salvar o jogo, desligar, religar e carregar. Conferir o `sa1vmu*.bin` e o `gfx.cfg`.
- [ ] Mudar uma opção no `zmenu` (`L+R+Baixo` por 3 s), salvar, reiniciar e conferir que ficou.
- **Falha:** save perdido, reboot ao gravar, `gfx.cfg` ignorado.

## 5. Controles e gráficos

- [ ] Z-Pad e Boomerang contínuos durante 10 minutos; segundo controle USB HID no co-op.
- [ ] GLES: `MIRRORED_REPEAT` sem watchdog, `IMemCache1_ClearCache` nos overlays, `GL_MAX_LIGHTS`.
- [ ] Taxa de quadros nas cenas mais pesadas (Windy Valley, Hot Shelter) com o profiler (`L+R+Esquerda`).

## 6. Registro de evidência

Para cada passo: build (hash do `.mod`), pacote instalado, cena, resultado (passou/falhou), foto ou captura, trecho do log. Falha sem build identificada não conta: o mesmo teste não se repete.

Documentos relacionados: `zeebo-port-roadmap.md` (estado e riscos), `texturas-ptbr.md`, `relatorio-legendas-ptbr-2026-12-04.md`.
