#!/usr/bin/env python3
"""Extrai tracos SA1TRACE v1 de um log (serial do zeebx, saida do Flycast, arquivo do PC).

  extract_serial.py LOG DESTDIR [--prefix NOME]
Cada ocorrencia de '#SA1TRACE=v1' abre uma sessao; escreve DESTDIR/NOME_N.trace e imprime, por sessao, o
numero de linhas T, se a linha E chegou e o resultado do analisador (INVALIDA/ok). Tira o prefixo de tempo
'[   123 ms] ' do zeebx. Linhas fora do esquema entre as de um traco (o log do emulador) sao descartadas e contadas.
"""
from __future__ import annotations

import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import trace_parse as tp  # noqa: E402

PREFIX = re.compile(r'^\[\s*\d+ ms\]\s?')
KEEP = re.compile(r'^(#[A-Za-z_0-9]+=|T seq=|E seq=|P s=)')


def sessions(lines):
    cur = None
    dropped = 0
    for raw in lines:
        s = PREFIX.sub('', raw.rstrip('\r\n'))
        if s.startswith('#SA1TRACE='):
            if cur is not None:
                yield cur, dropped
            cur, dropped = [s], 0
        elif cur is not None:
            if KEEP.match(s):
                cur.append(s)
            else:
                dropped += 1
    if cur is not None:
        yield cur, dropped


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    log, dest = argv[0], argv[1]
    prefix = argv[argv.index('--prefix') + 1] if '--prefix' in argv else 'sessao'
    os.makedirs(dest, exist_ok=True)
    rc = 0
    with open(log, errors='replace') as f:
        for n, (lines, dropped) in enumerate(sessions(f), 1):
            path = os.path.join(dest, f'{prefix}_{n}.trace')
            with open(path, 'w', encoding='ascii', errors='replace') as o:
                o.write('\n'.join(lines) + '\n')
            nt = sum(1 for l in lines if l.startswith('T '))
            has_end = any(l.startswith('E ') for l in lines)
            try:
                tr = tp.parse_file(path, require_end=False)
                verdict = f'ok ({len(tr.steps)} passos, {tr.attempts} tentativa(s)' + ('' if tr.end else '; SEM E: corte antes do fim') + ')'
            except tp.TraceError as e:
                verdict = f'INVALIDA: {e}'
                rc = 1
            print(f'{path}: {nt} linhas T, E={"sim" if has_end else "NAO"}, {dropped} linhas alheias; {verdict}')
    return rc


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
