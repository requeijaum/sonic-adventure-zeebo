#!/usr/bin/env python3
"""Auditoria mecânica do pacote de projeto das demos attract.

  check_requirements.py            confere o pacote; sai com 1 se algo falhar
  check_requirements.py --write    confere e escreve TRACE.md (matriz gerada)
  check_requirements.py --counts   imprime as contagens por nível

Confere: método e aceitação presentes; testes citados existem; simetria requisito↔teste; pareamento de nível
(SN/CON↔AT, LF/LQ↔ST, TR↔IT); a célula Satisfaz resolve; toda SN coberta por LF/LQ e todo LF/LQ realizado por TR; portões citados existem; riscos e
suposições nomeiam portão; decisões D-n e evidências E-n citadas existem uma única vez; IDs sem duplicata.
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

D = Path(__file__).resolve().parent
ID = re.compile(r'^[A-Z]{1,3}-\d+$')
METHOD = re.compile(r'^[IADT](, ?[IADT])*$')
PAIR = {'SN': 'AT', 'CON': 'AT', 'LF': 'ST', 'LQ': 'ST', 'TR': 'IT', 'IM': 'CT'}
MIN_ACCEPT = 40


def rows(path: Path):
    for line in path.read_text().splitlines():
        if not line.startswith('|'):
            continue
        cells = [c.strip() for c in line.strip().strip('|').split('|')]
        if cells and ID.match(cells[0]):
            yield cells


def ids(cell: str):
    return re.findall(r'[A-Z]{1,3}-\d+', cell)


def main() -> int:
    errors: list[str] = []
    req_files = [D / 'REQUIREMENTS.md', D / 'TECHNOLOGY.md']
    reqs: dict[str, list[str]] = {}
    tests: dict[str, list[str]] = {}
    assumptions: dict[str, list[str]] = {}
    allrows = [c for f in req_files if f.exists() for c in rows(f)]
    for c in allrows:
        k = c[0].split('-')[0]
        bucket = reqs if k in ('SN', 'CON', 'LF', 'LQ', 'TR', 'IM') else tests if k in ('AT', 'ST', 'IT', 'CT') else assumptions if k == 'A' else None
        if bucket is None:
            errors.append(f'{c[0]}: prefixo desconhecido')
            continue
        if c[0] in reqs or c[0] in tests or c[0] in assumptions:
            errors.append(f'{c[0]}: ID duplicado')
        bucket[c[0]] = c
    gates = set(re.findall(r'^## (G\d+)', (D / 'VV-PLAN.md').read_text(), re.M))
    risks = {c[0]: c for c in rows(D / 'RISK.md')}

    # requisitos
    for rid, c in reqs.items():
        if len(c) < 6:
            errors.append(f'{rid}: linha com {len(c)} colunas (esperado 6)')
            continue
        _, _, method, accept, sat, tst = c[:6]
        if not METHOD.match(method):
            errors.append(f'{rid}: método inválido "{method}"')
        if len(accept) < MIN_ACCEPT:
            errors.append(f'{rid}: aceitação curta ({len(accept)} < {MIN_ACCEPT} caracteres)')
        level = rid.split('-')[0]
        cited = ids(tst)
        if not cited:
            errors.append(f'{rid}: sem teste')
        for t in cited:
            if t not in tests:
                errors.append(f'{rid}: cita teste inexistente {t}')
                continue
            if t.split('-')[0] != PAIR[level]:
                errors.append(f'{rid}: nível errado, {level} cita {t} (esperado {PAIR[level]})')
            if rid not in ids(tests[t][2]):
                errors.append(f'{rid}: {t} não cita {rid} de volta')
        if level in ('LF', 'LQ', 'TR', 'IM'):
            parents = ids(sat)
            allowed = ('SN', 'CON') if level in ('LF', 'LQ') else ('LF', 'LQ') if level == 'TR' else ('TR',)
            if not parents:
                errors.append(f'{rid}: Satisfaz vazio')
            for p in parents:
                if p not in reqs or p.split('-')[0] not in allowed:
                    errors.append(f'{rid}: Satisfaz {p} não resolve para {"/".join(allowed)}')
    # testes
    for tid, c in tests.items():
        if len(c) < 4:
            errors.append(f'{tid}: linha com {len(c)} colunas (esperado 4)')
            continue
        for r in ids(c[2]):
            if r not in reqs:
                errors.append(f'{tid}: verifica {r} inexistente')
            elif tid not in ids(reqs[r][5]):
                errors.append(f'{tid}: verifica {r}, que não o cita')
        for g in re.findall(r'G\d+', c[3]):
            if g not in gates:
                errors.append(f'{tid}: portão {g} inexistente')
        if not re.findall(r'G\d+', c[3]):
            errors.append(f'{tid}: sem portão')
    # cobertura: toda SN satisfeita por ao menos um LF/LQ
    for sid in [r for r in reqs if r.startswith('SN-')]:
        if not any(sid in ids(c[4]) for r, c in reqs.items() if r.split('-')[0] in ('LF', 'LQ')):
            errors.append(f'{sid}: nenhum LF/LQ a satisfaz')
    if any(r.startswith('TR-') for r in reqs):
        for lid in [r for r in reqs if r.split('-')[0] in ('LF', 'LQ')]:
            if not any(lid in ids(c[4]) for r, c in reqs.items() if r.startswith('TR-')):
                errors.append(f'{lid}: nenhum TR o realiza')
    # suposições e riscos
    for aid, c in assumptions.items():
        if not re.findall(r'G\d+', c[2]) or any(g not in gates for g in re.findall(r'G\d+', c[2])):
            errors.append(f'{aid}: portão ausente ou inexistente')
    for rid, c in risks.items():
        if not any(g in gates for g in re.findall(r'G\d+', c[3])):
            errors.append(f'{rid}: risco sem portão que o decida')
    # decisões e evidências
    arch = (D / 'ARCHITECTURE.md').read_text()
    decisions = re.findall(r'^### (D-\d+)', arch, re.M)
    if len(decisions) != len(set(decisions)):
        errors.append('decisão com heading duplicado')
    evid = (D / 'annex' / 'EVIDENCE.md').read_text()
    evidences = re.findall(r'\*\*(E-\d+)', evid)
    if len(evidences) != len(set(evidences)):
        errors.append('evidência duplicada')
    for p in D.glob('*.md'):
        text = p.read_text()
        for d in set(re.findall(r'\bD-\d+\b', text)):
            if d not in decisions:
                errors.append(f'{p.name}: cita {d} sem heading em ARCHITECTURE.md')
        for e in set(re.findall(r'\bE-\d+\b', text)):
            if e not in evidences:
                errors.append(f'{p.name}: cita {e} sem item em annex/EVIDENCE.md')
        for r in set(re.findall(r'\bR-\d+\b', text)):
            if r not in risks:
                errors.append(f'{p.name}: cita {r} sem linha em RISK.md')

    if '--counts' in sys.argv:
        for k in ('SN', 'CON', 'LF', 'LQ', 'TR', 'AT', 'ST', 'IT'):
            print(k, sum(1 for i in {**reqs, **tests} if i.startswith(k + '-')))
        print('A', len(assumptions), 'R', len(risks), 'D', len(decisions), 'E', len(evidences), 'G', len(gates))
    if '--write' in sys.argv:
        out = ['# Matriz de rastreabilidade (gerada por `check_requirements.py --write`)', '',
               '| Requisito | Satisfaz | Testes | Portões dos testes |', '|---|---|---|---|']
        for rid, c in reqs.items():
            gs = sorted({g for t in ids(c[5]) if t in tests for g in re.findall(r'G\d+', tests[t][3])})
            out.append(f'| {rid} | {c[4]} | {c[5]} | {", ".join(gs)} |')
        (D / 'TRACE.md').write_text('\n'.join(out) + '\n')
    for e in errors:
        print('ERRO:', e)
    print('auditoria:', 'FALHOU' if errors else 'OK', f'({len(errors)} problemas)')
    return 1 if errors else 0


if __name__ == '__main__':
    sys.exit(main())
