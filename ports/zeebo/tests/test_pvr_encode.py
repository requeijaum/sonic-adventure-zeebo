#!/usr/bin/env python3
"""Roundtrip do encoder PVRT contra o decoder real do port (assets/pvr.c).
Uso: python3 ports/zeebo/tests/test_pvr_encode.py   (sai != 0 em falha)"""
import os, subprocess, sys, tempfile
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'tools'))
import pvr_encode as E  # noqa

ASSETS = os.path.join(HERE, '..', 'assets')
tmp = tempfile.mkdtemp(prefix='pvrenc_')
exe = os.path.join(tmp, 'pvr_dump')
subprocess.run(['gcc', '-O1', '-o', exe, os.path.join(HERE, 'pvr_dump.c'), os.path.join(ASSETS, 'pvr.c'),
                '-I' + ASSETS], check=True)


def c_decode(chunk):
    p = os.path.join(tmp, 'in.pvrt'); o = os.path.join(tmp, 'out.rgba')
    open(p, 'wb').write(chunk)
    r = subprocess.run([exe, p, o])
    assert r.returncode == 0, 'decoder C falhou rc=%d' % r.returncode
    b = open(o, 'rb').read()
    w, h = np.frombuffer(b[:8], dtype='<u4')
    return np.frombuffer(b[8:], dtype=np.uint8).reshape(h, w, 4)


def quant_err(pf):
    return {E.RGB565: (5, 3, 5, 0), E.ARGB1555: (5, 5, 5, 255), E.ARGB4444: (9, 9, 9, 9)}[pf]


rng = np.random.default_rng(1)
fails = 0
cases = []
for pf in (E.ARGB4444, E.ARGB1555, E.RGB565):
    for df in (E.RECT, E.TWIDDLED, E.TWIDDLED_MIP, 0x03):
        for (w, h) in ((64, 64), (128, 16), (256, 32), (32, 32), (512, 32)):
            if df in (E.TWIDDLED_MIP, 0x03) and w != h:
                continue
            cases.append((pf, df, w, h))
for pf, df, w, h in cases:
    img = rng.integers(0, 256, (h, w, 4), dtype=np.uint8)
    ch = E.encode_pvrt(img, pf, df)
    ref = E.decode_pvrt(ch)
    got = c_decode(ch)
    # expansao 5/6->8 bits difere por arredondamento entre os dois decoders: tolera 1
    ok = int(np.abs(ref.astype(int) - got.astype(int)).max()) <= (0 if pf == E.ARGB4444 else 1)
    tol = quant_err(pf)
    for c in range(4):
        if pf == E.RGB565 and c == 3:
            continue
        ok &= int(np.abs(got[..., c].astype(int) - img[..., c].astype(int)).max()) <= tol[c]
    if not ok:
        fails += 1
        print('FALHA pf=%d df=0x%02x %dx%d' % (pf, df, w, h))
print('%d casos, %d falhas' % (len(cases), fails))
sys.exit(1 if fails else 0)
