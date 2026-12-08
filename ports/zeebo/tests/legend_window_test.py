#!/usr/bin/env python3
"""Modelo da janela de legendas do jogo contra o corpus PT-BR: quantas linhas cada fala perde hoje.

  python3 ports/zeebo/tests/legend_window_test.py

A janela de mensagens e uma textura de 512 x 64 (altura 52 arredondada para potencia de 2 em bitmap_init_window,
src/system/util.c:151-157). Cada linha ocupa GLYPH_SIZE (24) + LINE_SPACING (4) = 28 px (util.c:25,52,332), entao a linha
k comeca em y = 28k: as linhas 0 e 1 aparecem inteiras, a 2 so com 8 das 24 linhas de pixels e a 3 em diante nao
aparecem (a escrita e recortada, ver zbitmap_clip.h). Este teste:
  1. confere no fonte que as constantes do modelo ainda valem (se mudarem, o modelo e o relatorio precisam rever);
  2. aplica o modelo as falas do build/zeebo/ptbr.ztx e imprime/valida o total de linhas perdidas.
(Esse e o modelo da janela ORIGINAL do decomp. O port a amplia para 512 x 128 em gen_patch.py; o bloco final deste teste
confere a janela patchada: nenhuma fala com 5+ linhas e nenhuma linha > 512 px fora do resumo.)
Nao e uma captura em jogo; e a consequencia aritmetica do codigo. Sai com 1 se uma constante do fonte mudou ou se o
corpus deixou de bater com o baseline (tools/ptbr_lines_baseline.json). Pula (0) sem build/zeebo/ptbr.ztx ou sem a tabela
de larguras.
"""
from __future__ import annotations

import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
sys.path.insert(0, os.path.join(HERE, '..', 'tools'))
import audit_ptbr_lines as A  # noqa: E402

TEX_H = 64


def source_constants() -> dict[str, int]:
    src = open(os.path.join(REPO, 'src', 'system', 'util.c'), encoding='utf-8').read()
    out = {}
    for name in ('GLYPH_SIZE', 'LINE_SPACING', 'LETTER_SPACING'):
        m = re.search(r'^#define %s (\d+)' % name, src, re.M)
        out[name] = int(m.group(1)) if m else -1
    return out


def visible_rows(k: int, step: int, glyph: int, tex_h: int = TEX_H) -> int:
    """Linhas de pixels visiveis da linha de texto k (0 = primeira) numa textura de tex_h linhas."""
    return max(0, min(glyph, tex_h - step * k))


def main() -> int:
    c = source_constants()
    if c != {'GLYPH_SIZE': 24, 'LINE_SPACING': 4, 'LETTER_SPACING': 2}:
        print('FALHA: constantes de src/system/util.c mudaram: %s (o modelo assume 24, 4 e 2)' % c)
        return 1
    ztx = os.path.join(REPO, 'build', 'zeebo', 'ptbr.ztx')
    widths = os.path.join(REPO, 'build', 'gen', 'src', 'system', 'util', 'font_widths.inc')
    if not (os.path.isfile(ztx) and os.path.isfile(widths)):
        print('legend_window: pulado (sem %s)' % os.path.relpath(ztx, REPO))
        return 0
    step = c['GLYPH_SIZE'] + c['LINE_SPACING']
    vis = [visible_rows(k, step, c['GLYPH_SIZE']) for k in range(6)]
    fails = 0
    if vis != [24, 24, 8, 0, 0, 0]:
        print('FALHA: modelo da janela mudou: linhas visiveis %s (esperado [24, 24, 8, 0, 0, 0])' % vis)
        fails += 1
    rows = A.analyze(ztx, widths)
    whole = sum(min(n, 2) for _, n, _, _ in rows)
    partial = sum(1 for _, n, _, _ in rows if n >= 3)
    lost = sum(max(0, n - 3) for _, n, _, _ in rows)
    first_lost = sum(1 for _, n, _, _ in rows if n >= 4)
    print('janela 512x%d, passo %d px: linhas visiveis %s' % (TEX_H, step, vis))
    print('%d falas: %d com a 3a linha cortada (8/24 px), %d com a 4a ou mais fora (%d linhas nunca aparecem)' % (
        len(rows), partial, first_lost, lost))
    base_path = os.path.join(REPO, 'ports', 'zeebo', 'tools', 'ptbr_lines_baseline.json')
    base = json.load(open(base_path))
    s = A.summarize(rows)
    if s['ge3'] != partial or s['ge4'] != first_lost:
        print('FALHA: contagens do modelo (%d, %d) divergem do audit (%d, %d)' % (partial, first_lost, s['ge3'], s['ge4']))
        fails += 1
    if s['ge3'] > base['ge3'] or s['ge4'] > base['ge4']:
        print('FALHA: o corpus piorou contra o baseline (%s)' % base)
        fails += 1
    # janela patchada (gen_patch.py): textura 512x128, MESSAGE_HEIGHT 108; so a 5a linha em diante se perde
    gp = open(os.path.join(HERE, '..', 'tools', 'gen_patch.py'), encoding='utf-8').read()
    if '#define MESSAGE_HEIGHT 108' not in gp or '(512 * 128)' not in gp:
        print('FALHA: gen_patch.py nao traz mais a janela de 4 linhas (MESSAGE_HEIGHT 108, 512 * 128)')
        fails += 1
    vis4 = [visible_rows(k, step, c['GLYPH_SIZE'], 128) for k in range(6)]
    if vis4 != [24, 24, 24, 24, 16, 0]:
        print('FALHA: modelo da janela de 4 linhas: %s' % vis4)
        fails += 1
    n5 = sum(1 for _, n, _, _ in rows if n >= 5)
    lost4 = sum(max(0, n - 4) for _, n, _, _ in rows)
    print('com a janela de 4 linhas: %d falas com 5 ou mais linhas (%d linhas ainda sem pagina)' % (n5, lost4))
    if n5:
        print('FALHA: %d falas com 5 ou mais linhas nao cabem na janela de 4 linhas (gen_ptbr._fit_px)' % n5)
        fails += 1
    wl = A.load_widths(widths)
    wide = sum(1 for _, t in A.read_ztx(ztx)
               if not t.startswith('\t') and max(A.line_px(l, wl) for l in t.lstrip('\a').split('\n')) > A.TEXTURE_W)
    print('falas com linha > 512 px fora do resumo (TAB): %d' % wide)
    if wide:
        print('FALHA: %d falas com linha > 512 px (o renderer quebraria no meio da palavra)' % wide)
        fails += 1
    print('legend_window: ok' if not fails else '%d falhas' % fails)
    return 1 if fails else 0


if __name__ == '__main__':
    raise SystemExit(main())
