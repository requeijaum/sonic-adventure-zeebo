# Verificação de áudio da release — 08/12/2026

Build: `sa1n.mod` `4ecbf924…` (`AUDIO=1`, carimbo `0x134a28d4`), instalado em `~/zeebo-roms-fullset/Sonic Adventure 1 (Zeebo Port)/mod/199258115`.
Método: `zeebx run … --dump-audio` (44,1 kHz, estéreo), idioma PT-BR. Corte inicial com as teclas do `check.sh` mais `b1` a cada 4 s; fases pelo
menu de debug (`DEBUG_TITLE` = linhas 3, 40, 65, 66 e 69, `.mod` e `.ovl` do build de debug sobre uma cópia por hard link da instalação, que não foi
alterada). Resultado do emulador, com escuta humana dos 10 trechos (ver o fim) e sem hardware.

## Medições objetivas

| Captura | Duração | Silêncio | Pico | Amostras no teto | Observações |
|---|---|---|---|---|---|
| título e menu | 90,0 s | 4 s (boot) | 1,000 | 1.316 (0,033%) | pausa de 0,8 s aos 10 s: logo → título |
| corte inicial | 170,0 s | 6 s | 1,000 | 6.841 | 4 trocas de faixa com fade e 1–2,7 s de silêncio; corte seco de ~200 ms aos 79 s (ver abaixo) |
| Emerald Coast (3) | 75,0 s | 14 s (boot/carga) | 1,000 | 1.163 | contínuo depois da carga |
| Station Square (40) | 75,0 s | 15 s | 1,000 | 32 | idem |
| Twinkle Cart (65) | 75,0 s | 14 s | 1,000 | 245 | idem |
| Sky Chase (66) | 75,0 s | 14 s | 1,000 | 4.641 | idem; mais carregado (tiros) |
| Chao Garden (69) | 75,0 s | 15 s | 1,000 | 1 | idem |

DC offset ≤ 0,0014 em todas. Duração do WAV igual ao tempo emulado.

## Faixa certa, no andamento certo (correlação com o MP3 instalado, 8 kHz)

| Captura | Faixa | Correlação | Ganho captura/fonte |
|---|---|---|---|
| título | `sah448_6.mp3` | 0,94 / 0,93 (50 e 70 s ↔ 39,86 e 59,86 s da fonte: 20,00 s = 20,00 s) | 0,96 |
| Emerald Coast | `ecoast1.mp3` | 0,976 | 0,86 |
| Station Square | `s_square.mp3` | 0,978 | 0,87 |
| Twinkle Cart | `circuit.mp3` | 0,974 | 0,80 |
| Chao Garden | `chao.mp3` | 0,975 (1,000 no refinamento) | 0,89 |
| Sky Chase | `scramble.mp3` | 0,805 (tiros por cima) | 0,82 |
| corte, 110 s | `evtbgm01.mp3` | 0,739 (vozes por cima) | — |

Deslocamentos dentro de ±4,5 ms. No menu, o trace de `IMedia` mostra `title2`, `option`, `title` e `charactr` na ordem esperada;
`title` casa com 0,913, `option` 0,63–0,64 e `charactr` 0,68 (tocam sobrepostos a SFX); `title2` (1,7 s) **não confirmado** (0,28).

## Vozes

As falas do corte inicial vêm de `event_adx.zva` (JP): os clipes 931–941 casam com z-score de 41 a 98 (mediana de 2.088 clipes como referência) em 86,45,
88,83, 114,4, 116,78, 127,99, 141,09, 147,72 e 149,09 s, em ordem de índice. `event_adx_en.zva` não casa (z ≤ 9,4, ruído). Vozes EN com `voice=en`:
**não testadas**.

## Estouro (clipping)

- Título: 0,033% na captura e 0,033% no MP3 de origem — é da fonte.
- Faixas de campo: 0% na captura (0,001–0,011% na fonte).
- Sky Chase (0,155% no trecho medido) e corte inicial: vêm da soma de música com SFX/vozes no mixer. Perceptibilidade não medida (precisa de escuta).

## Limites e pendências

- **Corte seco de ~200 ms aos 78,99 s** no corte inicial (música a −13 dB antes e −10 dB depois, silêncio digital no meio, sem evento de `IMedia` no trace
  disponível, que está truncado). Pode ser troca de cena, emenda de laço ou fome do buffer do emulador; **causa não determinada**.
- Escuta humana (Rafael, 08/12): os 10 trechos em FLAC de `~/zeebo-audio-verificacao-20261208/` foram ouvidos e **nada de errado foi percebido**, inclusive o 09 (Sky Chase, o mais carregado). O corte de ~200 ms aos 79 s **não está em nenhum trecho** (o 02 vai de 20 a 60 s e o 03 começa em 84 s), então segue sem avaliação auditiva.
- Não cobertos: SFX avaliados só por presença (trace `tsfx` de 24/11 e as capturas), FMVs, latência, streaming do cartão, polifonia no aparelho, vozes EN,
  estágios além dos cinco acima. O estudo de áudio Hi-Fi/SD continua proposta não validada.
- Ferramentas usadas (scratch, não versionadas): `~/.hermes/cache/scratch/aud/{match,gain,jingles,voices}.py`.
