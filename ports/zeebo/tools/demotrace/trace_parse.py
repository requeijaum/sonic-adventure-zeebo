#!/usr/bin/env python3
"""Leitor e validador do traco SA1TRACE v1 (ports/zeebo/docs/demo-attract/INTERFACES.md).

Valida cabecalho, esquema, hash rolante, sequencia e a gravacao (tamanho + FNV-1a de 64 bits contra a tabela
do G0). Ao primeiro defeito levanta TraceError com o numero da linha: sessao INVALIDA nunca chega ao diff (D-6).
So biblioteca padrao.
"""
from __future__ import annotations

import re
import struct
from dataclasses import dataclass, field

HEADER_KEYS = ['SA1TRACE', 'target', 'commit', 'flags', 'image', 'emu', 'demo', 'stage', 'act', 'char',
               'rec_size', 'rec_hash', 'level', 'controls']
TARGETS = ('PC', 'DC', 'ZEEBO')

# campos de simulacao, na ordem da linha T (antes do '|'); entram no hash e no diff
SIM_FIELDS = ['smp', 'on', 'l', 'r', 'x', 'y', 'px', 'py', 'pz', 'ax', 'ay', 'az', 'vx', 'vy', 'vz',
              'md', 'sm', 'fl', 'cx', 'cy', 'cz', 'ca', 'cb', 'cc', 'rn', 'rs', 'rl']
INFO_FIELDS = ['f', 'fs', 'ex', 'rt']
LINE_FIELDS = ['seq'] + SIM_FIELDS + ['h']
# larguras em bytes no hash (INTERFACES.md)
WIDTH = {'smp': 4, 'on': 4, 'l': 2, 'r': 2, 'x': 2, 'y': 2, 'md': 1, 'sm': 1, 'fl': 2, 'rn': 4, 'rs': 4, 'rl': 2}
HEX_MIN = {'on': 8, 'l': 2, 'r': 2, 'md': 2, 'sm': 2, 'fl': 4, 'rl': 4}
DEC_FIELDS = {'seq', 'smp', 'x', 'y', 'rn', 'rs', 'f', 'fs', 'ex'}
FLOAT_FIELDS = ['px', 'py', 'pz', 'vx', 'vy', 'vz', 'cx', 'cy', 'cz']
ANGLE_FIELDS = ['ax', 'ay', 'az', 'ca', 'cb', 'cc']

# (tamanho, FNV-1a 64 em hexadecimal) -> arquivo; os seis do disco JP (G0, runs.log)
KNOWN_RECORDINGS = {
    (30972, '0461acf634c43d14'): 'K_SONIC.BIN',  # sha256 1122c41b870f
    (39336, 'ef7762297bf7cdbb'): 'K_MILES.BIN',  # sha256 bc5d84b7b9e0
    (19200, 'b1df276d235664a1'): 'K_KNUCK.BIN',  # sha256 b93e74491553
    (32796, 'd4f1053051ba1f78'): 'K_AMY.BIN',  # sha256 7c033a09285a
    (24468, '11e48d34b18a40a1'): 'K_E102.BIN',  # sha256 e7277d5295c9
    (52356, '0a5b2f8e36f6b97d'): 'K_BIG.BIN',  # sha256 4f16731fdf57
}


class TraceError(Exception):
    def __init__(self, msg: str, line: int | None = None):
        self.line = line
        super().__init__(f'linha {line}: {msg}' if line else msg)


@dataclass
class Trace:
    header: dict[str, str]
    steps: list[dict[str, int]] = field(default_factory=list)
    end: dict[str, int] | None = None
    path: str = ''
    probes: list[str] = field(default_factory=list)

    @property
    def by_key(self) -> dict[tuple[int, int], dict[str, int]]:
        """passos por (tentativa, smp): o alinhamento do diff"""
        return {(s['att'], s['smp']): s for s in self.steps}

    @property
    def attempts(self) -> int:
        return (self.steps[-1]['att'] + 1) if self.steps else 0


def fnv1a64(data: bytes) -> int:
    h = 0xcbf29ce484222325
    for c in data:
        h = ((h ^ c) * 0x100000001b3) & 0xffffffffffffffff
    return h


def _fnv32(h: int, v: int, nbytes: int) -> int:
    for i in range(nbytes):
        h = ((h ^ ((v >> (8 * i)) & 0xff)) * 0x01000193) & 0xffffffff
    return h


def hash_step(prev: int, rec: dict[str, int]) -> int:
    """FNV-1a de 32 bits do passo, encadeado ao hash anterior (mesmo algoritmo de sa1_trace_core.c)."""
    h = 0x811C9DC5
    h = _fnv32(h, prev, 4)
    for k in SIM_FIELDS:
        h = _fnv32(h, rec[k] & 0xffffffff, WIDTH.get(k, 4))
    return h


def format_step(rec: dict[str, int], h: int) -> str:
    """A linha T exatamente como o C a escreve (sem o \\n); usada pelos testes de paridade."""
    parts = ['T', f"seq={rec['seq']}"]
    for k in SIM_FIELDS:
        v = rec[k]
        if k in DEC_FIELDS:
            parts.append(f'{k}={v}')
        else:
            parts.append(f'{k}={v & 0xffffffff:0{HEX_MIN.get(k, 8)}x}')
    parts.append(f'h={h:08x}')
    parts.append('|')
    parts += [f"f={rec['f']}", f"fs={rec['fs']}", f"ex={rec['ex']}", f"rt={rec['rt'] & 0xffffffff:08x}"]
    return ' '.join(parts)


def _int(k: str, v: str, ln: int) -> int:
    try:
        n = int(v, 10) if k in DEC_FIELDS else int(v, 16)
    except ValueError:
        raise TraceError(f'valor invalido em {k}={v!r}', ln) from None
    return n


def parse_lines(lines, *, known=KNOWN_RECORDINGS, path: str = '', require_end: bool = True) -> Trace:
    header: dict[str, str] = {}
    tr = Trace(header, path=path)
    prev_hash = 0
    seen_t = False
    for ln, raw in enumerate(lines, 1):
        line = raw.rstrip('\r\n')
        if not line:
            continue
        if line.startswith('#'):
            if seen_t:
                raise TraceError('cabecalho depois de linha de passo', ln)
            key, _, val = line[1:].partition('=')
            if line.startswith('#SA1TRACE ') and '=' not in line:
                key, val = 'SA1TRACE', line[len('#SA1TRACE '):]
            if key in header:
                raise TraceError(f'chave de cabecalho repetida: {key}', ln)
            header[key] = val
            continue
        if line.startswith('P ') and seen_t:
            tr.probes.append(line)  # sonda S: fora do diff dos passos, vira 'P s=<passo> <tag> <palavras hex>'
            continue
        if tr.end is not None:
            raise TraceError('linha depois da linha E', ln)
        if line.startswith('T '):
            if not seen_t:
                _check_header(header, known, ln)
                seen_t = True
            toks = line.split(' ')
            if '|' not in toks:
                raise TraceError("falta o separador '|'", ln)
            bar = toks.index('|')
            sim, info = toks[1:bar], toks[bar + 1:]
            exp = LINE_FIELDS
            if [t.partition('=')[0] for t in sim] != exp:
                raise TraceError(f'campos de simulacao fora do esquema: {[t.partition("=")[0] for t in sim]}', ln)
            if [t.partition('=')[0] for t in info] != INFO_FIELDS:
                raise TraceError('campos informativos fora do esquema', ln)
            rec: dict[str, int] = {}
            for t in sim + info:
                k, _, v = t.partition('=')
                n = _int(k, v, ln)
                if k in ('x', 'y') and not -32768 <= n <= 32767:
                    raise TraceError(f'{k} fora de 16 bits', ln)
                rec[k] = n
            if rec['seq'] != len(tr.steps):
                raise TraceError(f"seq {rec['seq']} descontinuo (esperado {len(tr.steps)})", ln)
            # a gravacao recomeca (smp volta a 0) quando a fase reinicia, p.ex. o personagem morre:
            # cada recomeco e uma tentativa (att); dentro dela smp anda de 1 em 1
            if not tr.steps:
                att, want_smp = 0, 0
            elif rec['smp'] == 0:
                att, want_smp = tr.steps[-1]['att'] + 1, 0
            else:
                att, want_smp = tr.steps[-1]['att'], tr.steps[-1]['smp'] + 1
            if rec['smp'] != want_smp:
                raise TraceError(f"smp {rec['smp']} fora de sequencia (esperado {want_smp} ou 0 para recomeco)", ln)
            rec['att'] = att
            want = hash_step(prev_hash, rec)
            if want != rec['h']:
                raise TraceError(f"hash rolante errado: emitido {rec['h']:08x}, recalculado {want:08x}", ln)
            prev_hash = want
            tr.steps.append(rec)
        elif line.startswith('E '):
            toks = dict(t.partition('=')[::2] for t in line.split(' ')[1:])
            if list(toks) != ['seq', 'smp', 'h']:
                raise TraceError('linha E fora do esquema', ln)
            e = {'seq': int(toks['seq']), 'smp': int(toks['smp']), 'h': int(toks['h'], 16)}
            if tr.steps and e['smp'] != tr.steps[-1]['smp'] + 1:
                raise TraceError(f"E.smp {e['smp']} difere do ultimo smp + 1", ln)
            if e['seq'] != len(tr.steps):
                raise TraceError(f"E.seq {e['seq']} difere do total de passos {len(tr.steps)}", ln)
            if e['h'] != prev_hash:
                raise TraceError('E.h difere do ultimo hash', ln)
            tr.end = e
        elif re.match(r'^S[1-4] ', line):
            continue  # linhas de nivel: fora do hash e do diff base
        else:
            raise TraceError(f'linha desconhecida: {line[:40]!r}', ln)
    if not seen_t:
        raise TraceError('sem nenhum passo T')
    if tr.end is None and require_end:
        raise TraceError('sem linha E: sessao incompleta (INVALIDA)')
    return tr


def _check_header(h: dict[str, str], known, ln: int) -> None:
    miss = [k for k in HEADER_KEYS if k not in h]
    if miss:
        raise TraceError(f'cabecalho incompleto, faltam {miss}', ln)
    if h['SA1TRACE'] != 'v1':
        raise TraceError('versao nao suportada', ln)
    if h['target'] not in TARGETS:
        raise TraceError(f"alvo desconhecido {h['target']!r}", ln)
    try:
        size = int(h['rec_size'])
    except ValueError:
        raise TraceError('rec_size invalido', ln) from None
    if known is not None and (size, h['rec_hash']) not in known:
        raise TraceError(f"gravacao fora da tabela do G0: tamanho {size}, FNV-1a64 {h['rec_hash']}", ln)


def parse_file(path: str, **kw) -> Trace:
    with open(path, encoding='ascii', errors='strict') as f:
        return parse_lines(f, path=path, **kw)


def float_from_bits(b: int) -> float:
    return struct.unpack('<f', struct.pack('<I', b & 0xffffffff))[0]


if __name__ == '__main__':
    import sys
    try:
        t = parse_file(sys.argv[1])
    except TraceError as e:
        print('INVALIDA:', e)
        sys.exit(2)
    print(f"ok: {len(t.steps)} passos, alvo {t.header['target']}, gravacao {KNOWN_RECORDINGS.get((int(t.header['rec_size']), t.header['rec_hash']), '?')}")
