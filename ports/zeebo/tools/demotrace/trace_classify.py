#!/usr/bin/env python3
"""Classifica a primeira divergencia (ARCHITECTURE.md, tabela de hipoteses). Nunca forca uma classe:
quando a evidencia comporta mais de uma, devolve PARCIAL com as candidatas; sem encaixe, DESCONHECIDA.

Classes: ENTRADA, ESTADO_INICIAL, RNG, ORDEM_ESTADO, NUMERICA, PARCIAL, DESCONHECIDA, SEM_DIVERGENCIA.
"""
from __future__ import annotations

from trace_diff import Divergence, _ulps
from trace_parse import ANGLE_FIELDS, FLOAT_FIELDS, Trace

INPUT = {'on', 'l', 'r', 'x', 'y'}
RNG = {'rn', 'rs', 'rl'}
STATE = {'md', 'sm', 'fl'}
NUM_FLOAT_ULPS = 4  # ate isto, a diferenca e de arredondamento
NUM_ANGLE_UNITS = 2


def classify(d: Divergence | None, a: Trace | None = None, b: Trace | None = None) -> dict:
    if d is None:
        return {'class': 'SEM_DIVERGENCIA', 'candidates': [], 'reason': 'todos os passos iguais'}
    if d.kind != 'valor':
        return {'class': 'DESCONHECIDA', 'candidates': [],
                'reason': 'um traco tem menos passos: cadencia/fim de gravacao, nao e campo de simulacao'}
    f = set(d.fields)
    if f & INPUT:
        return {'class': 'ENTRADA', 'candidates': ['ENTRADA'],
                'reason': f'campos de entrada diferem ja no passo {d.smp}: {sorted(f & INPUT)}'}
    if d.smp == 0:
        return {'class': 'ESTADO_INICIAL', 'candidates': ['ESTADO_INICIAL'],
                'reason': f'sem diferenca de entrada, mas {sorted(f)} diferem no passo 0'}
    cands: list[str] = []
    if f & RNG:
        cands.append('RNG')
    if f & STATE:
        cands.append('ORDEM_ESTADO')
    nums = f - RNG - STATE
    small = True
    for k in nums:
        if k in FLOAT_FIELDS:
            small &= _ulps(d.a[k], d.b[k]) <= NUM_FLOAT_ULPS
        elif k in ANGLE_FIELDS:
            small &= abs(d.a[k] - d.b[k]) <= NUM_ANGLE_UNITS
    if nums:
        cands.append('NUMERICA' if small else 'NUMERICA_OU_LOGICA')
    if cands == ['RNG']:
        return {'class': 'RNG', 'candidates': cands,
                'reason': f'so a contagem/valor do rand difere no passo {d.smp}; nenhum campo de estado ainda difere'}
    if cands == ['ORDEM_ESTADO']:
        return {'class': 'ORDEM_ESTADO', 'candidates': cands,
                'reason': f'mode/submode/flags diferem antes de qualquer posicao ou velocidade ({sorted(f)})'}
    if cands == ['NUMERICA']:
        return {'class': 'NUMERICA', 'candidates': cands,
                'reason': f'so campos numericos, todos dentro de {NUM_FLOAT_ULPS} ulps / {NUM_ANGLE_UNITS} unidades'}
    if cands:
        return {'class': 'PARCIAL', 'candidates': cands,
                'reason': f'mais de uma classe comporta {sorted(f)} no passo {d.smp}: separar por ablacao'}
    return {'class': 'DESCONHECIDA', 'candidates': [], 'reason': f'{sorted(f)} nao se encaixa na tabela'}
