#!/usr/bin/env python3
"""zcc.py REAL_CC ARGS...: a compiler wrapper that gives the game's C the SHC float pass (ZFLOATS=1, game.mk's CC).

make dc and the PC build give every constant and static initializer of a source SHC's value through
tools/floats.py before the compiler reads it; the Zeebo build did not, so a decimal constant that SHC rounds
toward zero (4.225F, 0.87F ...) was a different float here, a step of a demo's physics off the console's
(annex/RESULTADOS.md). A compile (-c -o OUT SRC.c) is preprocessed with the build's own flags, passed through
the pass under the release and flags the PC build uses for that source (tools/float_routes.txt, found by the
longest tail of SRC's path it lists), and compiled from the result. Any other call, a source with no route,
or one the pass refuses, runs as the compiler would have, and a refusal goes to stderr (the build keeps it in
OUT's .err), so that nothing is skipped silently."""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
cc = [sys.argv[1]]
args = sys.argv[2:]


def passthrough():
    sys.exit(subprocess.run(cc + args).returncode)


if '-c' not in args or '-o' not in args:
    passthrough()
out = args[args.index('-o') + 1]
srcs = [a for a in args if a.endswith('.c') and not a.startswith('-')]
if len(srcs) != 1 or not out.endswith('.o'):
    passthrough()
src = srcs[0]

routes = {}
with open(os.path.join(HERE, 'float_routes.txt')) as f:
    for line in f:
        if line.startswith('#') or not line.strip():
            continue
        parts = line.rstrip('\n').split('\t')
        routes[parts[0]] = (parts[1], parts[2].split() if len(parts) > 2 and parts[2] else [])

path = os.path.abspath(src).split('/')
route = None
for i in range(len(path)):
    route = routes.get('/'.join(path[i:]))
    if route:
        break
if not route:
    passthrough()

tmp = out[:-2] + '.i'
rest = []
skip = 0
for a in args:
    if skip:
        skip -= 1
    elif a in ('-c', src):
        continue
    elif a == '-o':
        skip = 1
    else:
        rest.append(a)
pre = subprocess.run(cc + rest + ['-E', '-o', tmp, src])
if pre.returncode:
    sys.exit(pre.returncode)
r = subprocess.run([sys.executable, os.path.join(ROOT, 'tools', 'floats.py'), '--shc', route[0]] + route[1] + [tmp],
                   capture_output=True, text=True)
if r.returncode:
    sys.stderr.write(f'zcc: floats.py refused {src}: {(r.stderr or r.stdout).strip()[:500]}\n')
    passthrough()
nodeps = []
skip = 0
for a in rest:
    if skip:
        skip -= 1
    elif a in ('-MMD', '-MD', '-MP'):
        continue
    elif a in ('-MF', '-MT', '-MQ'):
        skip = 1
    else:
        nodeps.append(a)
# ZFMA=1: onde o PC junta o produto na soma (as releases r26 e r32 do SHC; a r10 nao junta nenhum), o ARM11 nao tem FMAC e
# o GCC deixa o produto e a soma separados. O plugin de tools/gcc-zfma refaz a juncao do -ffp-contract=on como `fmaf`.
plug = os.environ.get('ZFMA_PLUGIN', '')
extra = ['-fplugin=' + plug] if plug and route[0] in ('r26', 'r32') else []
sys.exit(subprocess.run(cc + nodeps + extra + ['-c', '-x', 'cpp-output', '-o', out, tmp]).returncode)
