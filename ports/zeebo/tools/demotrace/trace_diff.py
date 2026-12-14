#!/usr/bin/env python3
"""Diff de dois tracos SA1TRACE v1: alinha pelo indice da amostra (smp), compara so os campos de simulacao,
bit a bit (tolerancia zero, D-3), e aponta o primeiro passo e campo que divergem, com contexto.

  trace_diff.py A.trace B.trace [--context N] [--classify] [--partial] [--per-field] [--ignore f1,f2]
--partial aceita traco sem a linha E (corte por tempo); sem ela a sessao incompleta e INVALIDA.
--ignore tira os campos listados da comparacao (ex.: rl, o rand do boot que fica no cabecalho nao;
  so serve para isolar um campo ja explicado, e o texto diz que ele foi ignorado).
Saida: 0 identicos, 1 divergentes, 2 sessao invalida (nao compara, D-6).
"""
from __future__ import annotations

import sys
from dataclasses import dataclass

from trace_parse import (ANGLE_FIELDS, FLOAT_FIELDS, SIM_FIELDS, Trace, TraceError, float_from_bits,
                         parse_file)

# ordem de causalidade para relatar: entrada, RNG, maquina de estados, posicao, angulos, velocidade, camera
REPORT_ORDER = ['on', 'l', 'r', 'x', 'y', 'rn', 'rs', 'rl', 'md', 'sm', 'fl', 'px', 'py', 'pz',
                'ax', 'ay', 'az', 'vx', 'vy', 'vz', 'cx', 'cy', 'cz', 'ca', 'cb', 'cc']
assert sorted(REPORT_ORDER) == sorted(set(SIM_FIELDS) - {'smp'})


@dataclass
class Divergence:
    smp: int
    fields: list[str]  # na ordem de REPORT_ORDER
    a: dict[str, int]
    b: dict[str, int]
    kind: str = 'valor'  # 'valor' | 'passo_faltante_em_a' | 'passo_faltante_em_b'
    att: int = 0  # tentativa da gravacao (recomeca quando a fase reinicia)


def _ulps(a: int, b: int) -> int:
    """distancia em ulps entre dois floats (padroes de bits); 2**31 se algum e NaN/inf"""
    def key(x: int) -> int:
        x &= 0xffffffff
        return (0x80000000 - x) if x & 0x80000000 else (x + 0x80000000)
    fa, fb = float_from_bits(a), float_from_bits(b)
    if fa != fa or fb != fb or abs(fa) == float('inf') or abs(fb) == float('inf'):
        return 1 << 31
    return abs(key(a) - key(b))


def first_divergence(a: Trace, b: Trace, ignore: frozenset[str] = frozenset()) -> Divergence | None:
    """primeiro (tentativa, smp) em que os campos de simulacao diferem; so a primeira tentativa e a que a
    gravacao define sem ambiguidade, as seguintes dependem de onde a primeira terminou"""
    sa, sb = a.by_key, b.by_key
    for key in sorted(set(sa) | set(sb)):
        att, smp = key
        if key not in sa:
            return Divergence(smp, [], {}, sb[key], 'passo_faltante_em_a', att)
        if key not in sb:
            return Divergence(smp, [], sa[key], {}, 'passo_faltante_em_b', att)
        diff = [k for k in REPORT_ORDER if k not in ignore and sa[key][k] != sb[key][k]]
        if diff:
            return Divergence(smp, diff, sa[key], sb[key], 'valor', att)
    return None


def per_field_first(a: Trace, b: Trace, att: int = 0,
                    ignore: frozenset[str] = frozenset()) -> dict[str, tuple[int, int, int] | None]:
    """por campo de simulacao: (primeiro smp que difere, valor em a, valor em b) na tentativa att, ou None"""
    sa, sb = a.by_key, b.by_key
    keys = sorted(k for k in set(sa) & set(sb) if k[0] == att)
    out: dict[str, tuple[int, int, int] | None] = {}
    for f in REPORT_ORDER:
        out[f] = None
        if f in ignore:
            continue
        for k in keys:
            if sa[k][f] != sb[k][f]:
                out[f] = (k[1], sa[k][f], sb[k][f])
                break
    return out


def describe(d: Divergence, a: Trace, b: Trace, context: int = 3) -> str:
    out = []
    na, nb = a.header['target'], b.header['target']
    if d.kind != 'valor':
        who = na if d.kind.endswith('_a') else nb
        out.append(f'DIVERGE no passo smp={d.smp} (tentativa {d.att}): o traco {who} nao tem esse passo '
                   f'({len(a.steps)} passos em {na}, {len(b.steps)} em {nb})')
        return '\n'.join(out)
    out.append(f'DIVERGE no passo smp={d.smp} (tentativa {d.att}): primeiro campo {d.fields[0]}; campos diferentes: {", ".join(d.fields)}')
    out.append(f'  {"campo":<6}{na:>12}{nb:>12}   (floats e angulos em hexadecimal; decimal entre parenteses)')
    for k in d.fields:
        va, vb = d.a[k], d.b[k]
        extra = ''
        if k in FLOAT_FIELDS:
            extra = f'  {float_from_bits(va):.9g} vs {float_from_bits(vb):.9g}  ({_ulps(va, vb)} ulps)'
        elif k in ANGLE_FIELDS:
            extra = f'  {va - vb:+d} unidades'
        out.append(f'  {k:<6}{va & 0xffffffff:>12x}{vb & 0xffffffff:>12x}{extra}')
    sa, sb = a.by_key, b.by_key
    lo = max(0, d.smp - context)
    out.append(f'  contexto (passos {lo}..{d.smp - 1} da tentativa {d.att}, todos iguais nos dois lados)')
    for s in range(lo, d.smp):
        k = (d.att, s)
        out.append(f'    smp={s}: iguais; rn={sa[k]["rn"]} pos=({sa[k]["px"]:08x},{sa[k]["py"]:08x},{sa[k]["pz"]:08x})')
    return '\n'.join(out)


def compare_headers(a: Trace, b: Trace) -> list[str]:
    """avisos (nao erros): o estimulo deve ser o mesmo para o diff ter sentido"""
    w = []
    for k in ('demo', 'stage', 'act', 'char', 'rec_size', 'rec_hash'):
        if a.header[k] != b.header[k]:
            w.append(f'cabecalhos diferem em {k}: {a.header[k]} vs {b.header[k]} (o estimulo nao e o mesmo)')
    return w


def main(argv: list[str]) -> int:
    ctx = 3
    classify = False
    partial = False
    per_field = False
    ignore: frozenset[str] = frozenset()
    args = []
    it = iter(argv)
    for x in it:
        if x == '--context':
            ctx = int(next(it))
        elif x == '--classify':
            classify = True
        elif x == '--partial':
            partial = True
        elif x == '--per-field':
            per_field = True
        elif x == '--ignore':
            fields = [f for f in next(it).split(',') if f]
            bad = [f for f in fields if f not in SIM_FIELDS or f == 'smp']
            if bad:
                print(f'INVALIDA: campo ignorado desconhecido: {", ".join(bad)}')
                return 2
            ignore = frozenset(fields)
        else:
            args.append(x)
    if len(args) != 2:
        print(__doc__)
        return 2
    try:
        a = parse_file(args[0], require_end=not partial)
        b = parse_file(args[1], require_end=not partial)
    except (TraceError, OSError) as e:
        print('INVALIDA:', e)
        return 2
    for w in compare_headers(a, b):
        print('AVISO:', w)
    if ignore:
        print(f'AVISO: campos ignorados na comparacao: {", ".join(sorted(ignore))}')
    d = first_divergence(a, b, ignore)
    if d is None:
        print(f'identicos: {len(a.steps)} passos de simulacao iguais bit a bit ({a.header["target"]} x {b.header["target"]})'
              + (f' (menos {", ".join(sorted(ignore))})' if ignore else ''))
        return 0
    print(describe(d, a, b, ctx))
    if per_field:
        print('  primeiro passo em que cada campo diverge (tentativa 0):')
        for f, v in per_field_first(a, b, ignore=ignore).items():
            shown = 'ignorado' if f in ignore else ('igual em todos os passos comparados' if v is None else
                                                    f'smp={v[0]:<5} {v[1] & 0xffffffff:08x} vs {v[2] & 0xffffffff:08x}')
            print(f'    {f:<3} ' + shown)
    if classify:
        from trace_classify import classify as cl
        r = cl(d, a, b)
        print(f'classe: {r["class"]}; candidatas: {", ".join(r["candidates"])}; motivo: {r["reason"]}')
    return 1


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
