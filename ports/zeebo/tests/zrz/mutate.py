#!/usr/bin/env python3
"""Plants one defect at a time in a copy of ../../zrz.c and requires test_zrz to fail on each.
A harness that passes a mutant proves nothing about the unmutated file. Usage: mutate.py [PAIRS]"""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = open(os.path.join(HERE, '..', '..', 'zrz.c')).read()
PAIRS = sys.argv[1] if len(sys.argv) > 1 else '400000'

MUTANTS = [
    ('fadd: no sticky borrow', 'r = m1 - m2 - (u64)st;', 'r = m1 - m2;'),
    ('fadd: both zeros', 'return (sa & sb) << 31;', 'return (sa | sb) << 31;'),
    ('fadd: cancellation sign', 'return 0; /* exact', 'return 0x80000000u; /* exact'),
    ('fadd: truncation to nearest', 'r >>= p - 23;', 'r = (r + ((u64)1 << (p - 24))) >> (p - 23);'),
    ('fmul: carry exponent', 'mant = (u32)(p >> 24);\n        e++;', 'mant = (u32)(p >> 24);'),
    ('fmul: rounding', 'mant = (u32)(p >> 23);', 'mant = (u32)((p + (1u << 22)) >> 23);'),
    ('fdiv: exponent on r<1', 'e--;\n    }\n    return pack(sign, e, (u32)q);', '}\n    return pack(sign, e, (u32)q);'),
    ('pack: overflow to inf', 'return (sign << 31) | MAXF;', 'return (sign << 31) | 0x7f800000u;'),
    ('pack: flush boundary', 'if (e <= 0) {', 'if (e < 0) {'),
    ('unpack: denormal exponent', 'ee = 1;\n        while', 'ee = 0;\n        while'),
    ('i2f: sign', 'return x < 0 ? r | 0x80000000u : r;', 'return r;'),
    ('fsqrt: odd exponent', 'm <<= 1;\n        e2--;', 'm <<= 1;'),
    ('fsqrt: root to nearest', 'return pack(0, e2 / 2 + 127, (u32)r);', 'return pack(0, e2 / 2 + 127, (u32)(r + (v > r)));'),
    ('ui2f: truncation', 'x >> (p - 23)', '(x + 1) >> (p - 23)'),
]

failed = 0
with tempfile.TemporaryDirectory(dir=os.environ.get('TMPDIR')) as tmp:
    for name, old, new in MUTANTS:
        if SRC.count(old) != 1:
            print(f'MUTANTE INVALIDO ({name}): {SRC.count(old)} ocorrencias de {old!r}')
            failed += 1
            continue
        c = os.path.join(tmp, 'zrz_mut.c')
        open(c, 'w').write(SRC.replace(old, new, 1))
        exe = os.path.join(tmp, 'mut')
        subprocess.run(['cc', '-std=c17', '-O2', '-o', exe, os.path.join(HERE, 'test_zrz.c'), c], check=True)
        r = subprocess.run([exe, PAIRS], capture_output=True, text=True)
        status = 'reprovado (bom)' if r.returncode else 'PASSOU (o teste nao pega)'
        if not r.returncode:
            failed += 1
        print(f'{name:34s} {status}')
print(f'{len(MUTANTS) - failed} de {len(MUTANTS)} mutantes pegos')
sys.exit(1 if failed else 0)
