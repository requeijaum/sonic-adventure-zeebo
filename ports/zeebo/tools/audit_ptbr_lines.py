#!/usr/bin/env python3
"""Triagem offline de legendas longas num .ztx (PT-BR por padrao), sem rodar o jogo.

Para cada entrada conta as linhas explicitas e estima a largura de cada linha em pixels com a
mesma metrica do jogo (font_widths + 1 por glifo, letter_spacing 2; acentuados usam a letra base,
como zloc_utf8_width). A janela de mensagens tem textura de 512x64: cabem 2 linhas inteiras (a 3a
tem so 8 px visiveis, a 4a nao aparece; ver docs/relatorio-legendas-ptbr-2026-12-04.md) e uma linha
mais larga que 512 px quebra sozinha no desenho.

E uma estimativa por metrica de fonte, nao uma contagem de falhas em runtime: o .ztx mistura dialogos,
menus, resumo e telas com outra janela; nao diz quais entradas o jogo realmente mostra, nem em que
tela. Use a lista para escolher casos a reproduzir (--where diz em que banco de mensagens cada hash esta).

  audit_ptbr_lines.py [--ztx build/zeebo/ptbr.ztx] [--list N] [--where] [--json] [--simulate-reflow [PX]]
                      [--max-lines K] [--max-px P] [--baseline F [--update-baseline]]

Sai com 1 se --max-lines/--max-px forem dados e houver entradas acima do limite, ou se --baseline for dado e
alguma contagem (>=3 linhas, >=4 linhas, linha > 512 px, maior numero de linhas) piorar. Melhorar nao reprova;
--update-baseline grava as contagens atuais como novo teto.
"""
from __future__ import annotations

import argparse
import collections
import json
import os
import re
import struct
import sys
import unicodedata

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
TEXTURE_W = 512
LETTER_SPACING = 2
BASELINE_KEYS = ('entries', 'ge3', 'ge4', 'over_px', 'max_lines')


def load_widths(path: str) -> list[int]:
    return [int(x) for x in re.findall(r'\d+', open(path).read())]


def glyph_w(ch: str, widths: list[int]) -> int:
    code = ord(ch)
    if code < 0x20:
        return 0
    base = ch
    if code >= 0x80:
        base = unicodedata.normalize('NFD', ch)[0]
        if ord(base) >= 0x80:
            return 24  # glifo largo (2 bytes) fora do mapa Latin-1
    i = ord(base) - 0x20
    return (widths[i] + 1) if 0 <= i < len(widths) else 24


def line_px(line: str, widths: list[int]) -> int:
    ws = [glyph_w(c, widths) for c in line]
    return sum(w + LETTER_SPACING for w in ws) - LETTER_SPACING if ws else 0


def read_ztx(path: str) -> list[tuple[int, str]]:
    b = open(path, 'rb').read()
    magic, n = struct.unpack_from('<II', b, 0)
    out = []
    for i in range(n):
        lo, hi, ol = struct.unpack_from('<III', b, 8 + i * 12)
        off, ln = ol & 0x3FFFFF, ol >> 22
        out.append(((hi << 32) | lo, b[off:off + ln].decode('utf-8', 'replace')))
    return out


def analyze(ztx: str, widths_path: str) -> list[tuple[int, int, int, str]]:
    """Uma linha por entrada: (hash, numero de linhas, maior linha em px, texto sem prefixo de controle)."""
    widths = load_widths(widths_path)
    rows = []
    for h, text in read_ztx(ztx):
        body = text.lstrip('\t\a')
        lines = body.split('\n')
        pxs = [line_px(l, widths) for l in lines]
        rows.append((h, len(lines), max(pxs) if pxs else 0, body))
    return rows


def summarize(rows: list[tuple[int, int, int, str]]) -> dict[str, int]:
    return {
        'entries': len(rows),
        'ge3': sum(1 for r in rows if r[1] >= 3),
        'ge4': sum(1 for r in rows if r[1] >= 4),
        'over_px': sum(1 for r in rows if r[2] > TEXTURE_W),
        'max_lines': max((r[1] for r in rows), default=0),
    }


def summarize_files(ztx: str, widths_path: str) -> dict[str, int] | None:
    """Para o manifesto do build: None se faltar o .ztx ou a tabela de larguras."""
    if not (os.path.isfile(ztx) and os.path.isfile(widths_path)):
        return None
    return summarize(analyze(ztx, widths_path))


def wrap_px(text: str, max_px: int, widths: list[int]) -> list[str]:
    """Quebra em palavras sem passar de max_px (uma palavra maior que max_px fica sozinha na linha)."""
    lines: list[str] = []
    cur = ''
    for w in text.split(' '):
        cand = (cur + ' ' + w) if cur else w
        if not cur or line_px(cand, widths) <= max_px:
            cur = cand
        else:
            lines.append(cur)
            cur = w
    if cur:
        lines.append(cur)
    return lines


def reflow_px(body: str, max_px: int, widths: list[int]) -> str:
    """Re-quebra por pixel uma fala com alguma linha acima de max_px, no menor numero de linhas e com
    as linhas o mais equilibradas possivel (menor largura-alvo que ainda cabe nesse numero). Nao muda as
    palavras; falas que ja cabem voltam iguais."""
    lines = body.split('\n')
    if max(line_px(l, widths) for l in lines) <= max_px:
        return body
    flat = ' '.join(l.strip() for l in lines if l.strip())
    n = len(wrap_px(flat, max_px, widths))
    for target in range(120, max_px + 1, 4):
        cand = wrap_px(flat, target, widths)
        if len(cand) <= n and max(line_px(l, widths) for l in cand) <= max_px:
            return '\n'.join(cand)
    return '\n'.join(wrap_px(flat, max_px, widths))


def simulate_reflow(rows: list[tuple[int, int, int, str]], widths: list[int], max_px: int) -> tuple[list, int]:
    out = []
    changed = 0
    for h, n, px, body in rows:
        nb = reflow_px(body, max_px, widths) if px > max_px else body
        changed += nb != body
        ls = nb.split('\n')
        out.append((h, len(ls), max(line_px(l, widths) for l in ls), nb))
    return out, changed


def where_map(bank_dir: str) -> dict[int, str]:
    """hash -> 'banco pessoa P ramo R item I' para as falas dos bancos de mensagens de campo
    (build/zeebo/*mes*.bin), com o mesmo hash que o jogo usa (FNV-1a 64 do texto JP sem o prefixo)."""
    sys.path.insert(0, HERE)
    import gen_ptbr  # importa tudo do gerador; so quando --where e pedido
    out: dict[int, str] = {}
    if not os.path.isdir(bank_dir):
        return out
    for fn in sorted(os.listdir(bank_dir)):
        if 'mes' not in fn.lower() or not fn.lower().endswith('.bin'):
            continue
        rows = gen_ptbr._parse_field_messages(open(os.path.join(bank_dir, fn), 'rb').read())
        for p, person in enumerate(rows):
            for r, branch in enumerate(person):
                for i, sj in enumerate(branch):
                    body = sj[1:] if sj[:1] in (b'\t', b'\a') else sj
                    if body and any(c >= 0x80 for c in body):
                        out.setdefault(gen_ptbr.fnv1a_64(body), '%s pessoa %d ramo %d item %d' % (fn, p, r, i))
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument('--ztx', default=os.path.join(REPO, 'build', 'zeebo', 'ptbr.ztx'))
    ap.add_argument('--widths', default=os.path.join(REPO, 'build', 'gen', 'src', 'system', 'util', 'font_widths.inc'))
    ap.add_argument('--banks', default=os.path.join(REPO, 'build', 'zeebo'), help='pasta dos *_mes_*.bin (para --where)')
    ap.add_argument('--list', type=int, default=10, help='quantas entradas piores listar')
    ap.add_argument('--where', action='store_true', help='mostrar banco/pessoa/ramo/item de cada hash listado')
    ap.add_argument('--json', action='store_true', help='imprimir so o resumo em JSON')
    ap.add_argument('--max-lines', type=int, default=0)
    ap.add_argument('--max-px', type=int, default=0)
    ap.add_argument('--baseline', default='', help='JSON com o teto de cada contagem')
    ap.add_argument('--update-baseline', action='store_true')
    ap.add_argument('--simulate-reflow', nargs='?', const=500, type=int, default=0, metavar='PX',
                    help='so simula (nao grava nada) a quebra por pixel das falas acima de PX (padrao 500) e compara as contagens')
    a = ap.parse_args()
    if not os.path.isfile(a.ztx) or not os.path.isfile(a.widths):
        print('falta %s ou %s' % (a.ztx, a.widths), file=sys.stderr)
        return 2
    rows = analyze(a.ztx, a.widths)
    summ = summarize(rows)
    if a.simulate_reflow:
        new, changed = simulate_reflow(rows, load_widths(a.widths), a.simulate_reflow)
        moved = sum(1 for o, n in zip(rows, new) if o[3] != n[3] and o[3].split() != n[3].split())
        print('simulacao: quebra por pixel (max %d px) mudaria %d de %d falas; palavras alteradas em %d' % (
            a.simulate_reflow, changed, len(rows), moved))
        print('antes : %s' % {k: summ[k] for k in BASELINE_KEYS})
        print('depois: %s' % {k: summarize(new)[k] for k in BASELINE_KEYS})
        return 1 if moved else 0
    if a.json:
        print(json.dumps(summ, sort_keys=True))
    else:
        hist = collections.Counter(min(r[1], 6) for r in rows)
        print('%s: %d entradas' % (os.path.relpath(a.ztx, REPO) if a.ztx.startswith(REPO) else a.ztx, len(rows)))
        print('linhas explicitas por entrada: ' + ', '.join(
            '%s%s: %d' % (k, '+' if k == 6 else '', hist[k]) for k in sorted(hist)))
        print('>=3 linhas: %d | >=4 linhas: %d | linha estimada > %d px: %d' % (
            summ['ge3'], summ['ge4'], TEXTURE_W, summ['over_px']))
        where = where_map(a.banks) if a.where else {}

        def show(title: str, picked: list[tuple[int, int, int, str]]) -> None:
            if not picked:
                return
            print('\n%s (hash | linhas | maior linha em px | texto%s):' % (title, ' | onde' if a.where else ''))
            for h, n, px, body in picked:
                extra = ' | ' + where.get(h, 'fora dos bancos de campo') if a.where else ''
                print('  %016x | %d | %4d | %s%s' % (h, n, px, body.replace('\n', ' / ')[:90], extra))

        show('piores por numero de linhas', sorted(rows, key=lambda r: (-r[1], -r[2]))[:a.list])
        show('piores por largura', sorted((r for r in rows if r[2] > TEXTURE_W), key=lambda r: -r[2])[:a.list])

    bad = [r for r in rows if (a.max_lines and r[1] > a.max_lines) or (a.max_px and r[2] > a.max_px)]
    if bad:
        print('\n%d entradas acima do limite pedido' % len(bad))
    rc = 1 if bad else 0
    if a.baseline:
        if a.update_baseline:
            snap = {k: summ[k] for k in BASELINE_KEYS}
            with open(a.baseline, 'w') as f:
                json.dump(snap, f, indent=1, sort_keys=True)
                f.write('\n')
            print('baseline gravado em %s: %s' % (a.baseline, snap))
        else:
            base = json.load(open(a.baseline))
            worse = {k: (base[k], summ[k]) for k in BASELINE_KEYS if k in base and summ[k] > base[k]}
            better = {k: (base[k], summ[k]) for k in BASELINE_KEYS if k in base and summ[k] < base[k]}
            if worse:
                print('PIOROU contra %s (teto -> atual): %s' % (a.baseline, worse), file=sys.stderr)
                rc = 1
            else:
                print('legendas: dentro do baseline%s' % (' (melhorou: %s; use --update-baseline)' % better if better else ''))
    return rc


if __name__ == '__main__':
    raise SystemExit(main())
