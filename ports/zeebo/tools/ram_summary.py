#!/usr/bin/env python3
"""Resume as linhas de RAM do port num log (zeebx ou console), para o passe fisico e para o check.sh.

O port escreve:
  sa1z: ram livre=<B> total=<B> maior bloco=<B>          (no boot, app.c)
  sa1z: mem livre KB 0x...                               (a cada janela do profiler, app.c)
  sa1z: mem minimo livre KB 0x...
  sa1z: mem maior bloco KB 0x...
  sa1z: main pilha do jogo (bytes) 0x...                  (pilha da corrotina do jogo, 128 KiB; zthreads.c)
No zeebx total e maior bloco vem 0 (a emulacao nao os informa) e o heap e 64 MiB: o numero serve de
tendencia entre builds, nao como folga do console. O zeebx tambem deduplica linhas iguais depois de um
burst inicial (prof=1L grava todas as janelas em udata/tprof.log).

  ram_summary.py [LOG ...] [--min-free-kb N]     (sem LOG le a entrada padrao)
Sai com 1 se --min-free-kb for dado e o minimo observado ficar abaixo, ou se --max-stack-pct for dado e a pilha do jogo
passar dessa porcentagem de --stack-size; 2 se nao houver nenhuma linha de RAM nem de pilha. So a pilha da corrotina do
jogo e medida (o port a loga quando cresce mais de 1 KiB, a cada 64 quadros); as pilhas de 32 KiB das threads do jogo
so tem a checagem de canario (zthreads_check).
"""
from __future__ import annotations

import argparse
import re
import sys

BOOT = re.compile(r'sa1z: ram livre=(\d+) total=(\d+) maior bloco=(\d+)')
STACK = re.compile(r'sa1z: main pilha do jogo \(bytes\) 0x([0-9a-fA-F]+)')
GAME_STACK_BYTES = 0x20000  # GAME_STACK em zthreads.c
MEM = re.compile(r'sa1z: mem (livre KB|minimo livre KB|maior bloco KB) 0x([0-9a-fA-F]+)')


def parse(text: str) -> dict:
    boots = [tuple(int(x) for x in m.groups()) for m in BOOT.finditer(text)]
    mem: dict[str, list[int]] = {'livre KB': [], 'minimo livre KB': [], 'maior bloco KB': []}
    for m in MEM.finditer(text):
        v = int(m.group(2), 16)
        if v >= 0x80000000:  # zlog imprime int: negativo vira 0x8.. ou 0xF..; nunca e um tamanho valido
            continue
        mem[m.group(1)].append(v)
    stack = [v for v in (int(m.group(1), 16) for m in STACK.finditer(text)) if v < 0x80000000]
    return {'boots': boots, 'mem': mem, 'stack': stack}


def fmt_mib(b: int) -> str:
    return '%.2f MiB' % (b / 1048576)


def summarize(r: dict, stack_size: int = GAME_STACK_BYTES) -> tuple[list[str], int | None]:
    out = []
    observed = []
    for livre, total, maior in r['boots'][:1]:
        out.append('boot: livre %s (%d B), total %s, maior bloco %s' % (
            fmt_mib(livre), livre, fmt_mib(total) if total else 'nao informado',
            fmt_mib(maior) if maior else 'nao informado'))
        observed.append(livre // 1024)
    if len(r['boots']) > 1:
        out.append('(%d linhas de boot; mostrei a primeira)' % len(r['boots']))
    for k, vals in r['mem'].items():
        if vals:
            out.append('mem %s: %d amostras, min %d, ultimo %d, max %d' % (k, len(vals), min(vals), vals[-1], max(vals)))
            if k in ('livre KB', 'minimo livre KB'):
                observed.append(min(vals))
    if r.get('stack'):
        peak = max(r['stack'])
        out.append('pilha do jogo: pico %d B (%.1f%% de %d KiB)' % (peak, 100.0 * peak / stack_size, stack_size // 1024))
    if not r['boots'] and not any(r['mem'].values()) and not r.get('stack'):
        return ['sem linhas de RAM (o profiler registra "mem ..." so com prof ligado)'], None
    return out, (min(observed) if observed else None)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument('logs', nargs='*')
    ap.add_argument('--min-free-kb', type=int, default=0)
    ap.add_argument('--stack-size', type=int, default=GAME_STACK_BYTES)
    ap.add_argument('--max-stack-pct', type=float, default=0.0)
    a = ap.parse_args()
    text = ''.join(open(p, errors='replace').read() for p in a.logs) if a.logs else sys.stdin.read()
    r = parse(text)
    lines, low = summarize(r, a.stack_size)
    print('\n'.join(lines))
    if a.max_stack_pct and r['stack'] and 100.0 * max(r['stack']) / a.stack_size > a.max_stack_pct:
        print('pilha do jogo acima de %.0f%% de %d B' % (a.max_stack_pct, a.stack_size), file=sys.stderr)
        return 1
    if low is None and not r['stack']:
        return 2
    if a.min_free_kb and low < a.min_free_kb:
        print('minimo livre observado %d KB < %d KB' % (low, a.min_free_kb), file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
