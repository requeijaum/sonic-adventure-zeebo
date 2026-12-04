#!/usr/bin/env python3
"""Avisa quando o "Build atual" documentado nao bate com build/zeebo/.build_manifest.

  doc_state_check.py [--manifest build/zeebo/.build_manifest] [DOC ...]
  (padrao: ports/zeebo/docs/zeebo-port-roadmap.md e todo.md, se existir)

Procura, nas linhas que contem "Build atual", o primeiro prefixo de hash do sa1g.mod (`abcdef12...` ou o hash inteiro), o
carimbo dos overlays (`0xhhhhhhhh`) e se o documento diz que o audio esta ligado/desligado, e compara com o manifesto.
Doc sem linha "Build atual" e erro: o numero do build tem de estar escrito em algum lugar para poder ser conferido.
Sai com 1 se algo divergir; 2 se faltar o manifesto (nao ha build para comparar).
"""
from __future__ import annotations

import argparse
import os
import re
import sys

REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..'))


def parse_manifest(text: str) -> dict[str, str]:
    m = {}
    mod = re.search(r'^sa1g\.mod: ([0-9a-f]{64})', text, re.M)
    if mod:
        m['sha'] = mod.group(1)
    st = re.search(r'carimbos: (0x[0-9a-f]{8}) x\d+', text)
    if st and 'MISTURADOS' not in text:
        m['stamp'] = st.group(1)
    au = re.search(r'^audio no modulo: (\S+)', text, re.M)
    if au:
        m['audio'] = au.group(1)
    return m


def check_doc(name: str, doc: str, m: dict[str, str]) -> list[str]:
    lines = [l for l in doc.splitlines() if 'Build atual' in l]
    if not lines:
        return ['%s: sem linha "Build atual" para conferir' % name]
    probs = []
    for l in lines:
        for pre in re.findall(r'`([0-9a-f]{8,64})(?:…|\.\.\.)?`', l)[:1]:  # so o primeiro: as demais sao builds citados
            if 'sha' in m and not m['sha'].startswith(pre):
                probs.append('%s: hash %s… difere do manifesto (%s…)' % (name, pre[:8], m['sha'][:8]))
        for st in re.findall(r'`(0x[0-9a-f]{8})`', l)[:1]:
            if 'stamp' in m and st != m['stamp']:
                probs.append('%s: carimbo %s difere do manifesto (%s)' % (name, st, m['stamp']))
        if 'audio' in m:
            on = re.search(r'[aáÁ]udio no m[oó]dulo: ligado|audio ligado', l, re.I)
            off = re.search(r'DESLIGADO', l)
            if m['audio'] == 'ligado' and off and not on:
                probs.append('%s: diz audio DESLIGADO, o manifesto diz ligado' % name)
            if m['audio'] == 'DESLIGADO' and on and not off:
                probs.append('%s: diz audio ligado, o manifesto diz DESLIGADO' % name)
    return probs


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument('--manifest', default=os.path.join(REPO, 'build', 'zeebo', '.build_manifest'))
    ap.add_argument('docs', nargs='*')
    a = ap.parse_args()
    if not os.path.isfile(a.manifest):
        print('sem manifesto: %s' % a.manifest, file=sys.stderr)
        return 2
    docs = a.docs or [p for p in (os.path.join(REPO, 'ports', 'zeebo', 'docs', 'zeebo-port-roadmap.md'),
                                  os.path.join(REPO, 'todo.md')) if os.path.isfile(p)]
    m = parse_manifest(open(a.manifest, encoding='utf-8').read())
    if 'sha' not in m:
        print('manifesto sem a linha do sa1g.mod', file=sys.stderr)
        return 2
    probs = []
    for d in docs:
        probs += check_doc(os.path.relpath(d, REPO), open(d, encoding='utf-8').read(), m)
    for p in probs:
        print('DESATUALIZADO:', p)
    if not probs:
        print('docs em dia com o manifesto (sa1g.mod %s…, audio %s, %s)' % (
            m['sha'][:8], m.get('audio', '?'), m.get('stamp', 'carimbos mistos')))
    return 1 if probs else 0


if __name__ == '__main__':
    raise SystemExit(main())
