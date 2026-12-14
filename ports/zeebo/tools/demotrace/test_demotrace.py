#!/usr/bin/env python3
"""Testes do harness do traco SA1TRACE v1 (ST-4, ST-6, IT-3, IT-4, IT-6 e partes de IT-5/IT-7).

  python3 test_demotrace.py            (da pasta, ou com PYTHONPATH apontando para ela)
Cobre: parser (defeitos injetados), diff (1 bit, passo faltante, cadencia diferente, desempenho),
classificador (casos de controle e ambiguo), paridade C x Python do sa1_trace_core.c e o FNV-1a64 da gravacao real.
"""
from __future__ import annotations

import os
import random
import shutil
import subprocess
import sys
import tempfile
import time
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import make_images  # noqa: E402
import trace_diff  # noqa: E402
import trace_parse as tp  # noqa: E402
from trace_classify import classify  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..', '..'))
TRACE_C = os.path.join(ROOT, 'ports', 'trace')
K_SONIC = os.path.expanduser('~/zeebo-roms-fullset/Sonic Adventure 1 (Zeebo Port)/mod/199258115/k_sonic.bin')

HEADER = {
    'SA1TRACE': 'v1', 'target': 'ZEEBO', 'commit': 'abc1234', 'flags': 'SA1_TRACE_LEVEL=0', 'image': 'n/a',
    'emu': 'zeebx', 'demo': '1', 'stage': '4', 'act': '0', 'char': '0', 'rec_size': '30972',
    'rec_hash': '0461acf634c43d14', 'level': '0', 'controls': 'none',
}


def make_steps(n: int = 200, seed: int = 1):
    rng = random.Random(seed)
    steps = []
    pos = [0x44000000, 0x42000000, 0x45000000]
    for i in range(n):
        s = {'seq': i, 'smp': i, 'on': rng.choice([0, 0x40, 0x200]), 'l': 0, 'r': 0,
             'x': rng.randint(-100, 100), 'y': rng.randint(-100, 100)}
        for k in ('px', 'py', 'pz'):
            pos[('px', 'py', 'pz').index(k)] += 0x100
            s[k] = pos[('px', 'py', 'pz').index(k)]
        s.update(ax=0, ay=i * 3, az=0, vx=0x3f800000, vy=0, vz=0, md=2, sm=1, fl=0x10, cx=0x44100000,
                 cy=0x42100000, cz=0x45100000, ca=0, cb=i, cc=0, rn=i * 2, rs=1, rl=(i * 77) & 0x7fff,
                 f=i // 2 + 1, fs=i % 2, ex=0, rt=0x8c012345)
        steps.append(s)
    return steps


def render(steps, header=HEADER, end=True, drop=None, hdr_drop=None):
    out = []
    for k, v in header.items():
        if k == hdr_drop:
            continue
        out.append(f'#{k}={v}')
    h = 0
    for i, s in enumerate(steps):
        h = tp.hash_step(h, s)
        if i != drop:
            out.append(tp.format_step(s, h))
    if end:
        out.append(f'E seq={len(steps)} smp={len(steps)} h={h:08x}')
    return out


def must_diverge(a, b):
    d = trace_diff.first_divergence(a, b)
    assert d is not None, 'esperava divergencia'
    return d


def parsed(steps, **kw):
    return tp.parse_lines([l + '\n' for l in render(steps, **kw)])


class ParserTests(unittest.TestCase):
    def test_valid(self):
        t = parsed(make_steps())
        self.assertEqual(len(t.steps), 200)
        assert t.end is not None
        self.assertEqual(t.end['seq'], 200)

    def test_rejects_missing_line(self):
        with self.assertRaisesRegex(tp.TraceError, r'seq 6 descontinuo \(esperado 5\)'):
            parsed(make_steps(), drop=5)

    def test_rejects_tampered_hash(self):
        lines = render(make_steps())
        i = next(n for n, l in enumerate(lines) if l.startswith('T seq=7 '))
        lines[i] = lines[i].replace('px=', 'px=0', 1) if False else lines[i].replace(' vy=00000000', ' vy=00000001')
        with self.assertRaisesRegex(tp.TraceError, 'hash rolante errado'):
            tp.parse_lines([l + '\n' for l in lines])

    def test_rejects_missing_header_key(self):
        with self.assertRaisesRegex(tp.TraceError, 'cabecalho incompleto'):
            parsed(make_steps(), hdr_drop='rec_hash')

    def test_rejects_unknown_recording(self):
        hdr = dict(HEADER, rec_hash='deadbeefdeadbeef')
        with self.assertRaisesRegex(tp.TraceError, 'fora da tabela do G0'):
            parsed(make_steps(), header=hdr)

    def test_rejects_truncated_no_end(self):
        with self.assertRaisesRegex(tp.TraceError, 'sem linha E'):
            parsed(make_steps(), end=False)

    def test_rejects_wrong_version_and_target(self):
        with self.assertRaisesRegex(tp.TraceError, 'versao'):
            parsed(make_steps(), header=dict(HEADER, SA1TRACE='v2'))
        with self.assertRaisesRegex(tp.TraceError, 'alvo desconhecido'):
            parsed(make_steps(), header=dict(HEADER, target='XBOX'))

    def test_rejects_schema_violation(self):
        lines = render(make_steps())
        i = next(n for n, l in enumerate(lines) if l.startswith('T seq=3 '))
        lines[i] = lines[i].replace(' rn=', ' rx=')
        with self.assertRaisesRegex(tp.TraceError, 'fora do esquema'):
            tp.parse_lines([l + '\n' for l in lines])

    def test_restart_is_an_attempt(self):
        steps = make_steps(10) + make_steps(4)
        for i, st in enumerate(steps):
            st['seq'] = i
        for i, st in enumerate(steps[10:]):
            st['smp'] = i
        lines = ['#%s=%s' % kv for kv in HEADER.items()]
        h = 0
        for st in steps:
            h = tp.hash_step(h, st)
            lines.append(tp.format_step(st, h))
        lines.append(f'E seq=14 smp=4 h={h:08x}')
        t = tp.parse_lines([l + '\n' for l in lines])
        self.assertEqual(t.attempts, 2)
        self.assertEqual([(s['att'], s['smp']) for s in t.steps][9:12], [(0, 9), (1, 0), (1, 1)])

    def test_rejects_smp_jump(self):
        steps = make_steps(10)
        steps[5]['smp'] = 7
        with self.assertRaisesRegex(tp.TraceError, 'fora de sequencia'):
            parsed(steps)

    def test_size_budget(self):
        lines = render(make_steps(2580))
        self.assertLessEqual(max(len(l) for l in lines) + 1, 400)
        self.assertLessEqual(sum(len(l) + 1 for l in lines), int(1.1 * 1024 * 1024))


class DiffTests(unittest.TestCase):
    def test_identical(self):
        a, b = parsed(make_steps()), parsed(make_steps())
        self.assertIsNone(trace_diff.first_divergence(a, b))

    def test_one_bit_flip_is_located(self):
        sa, sb = make_steps(), make_steps()
        sb[120]['vz'] ^= 1
        a, b = parsed(sa), parsed(sb)
        d = must_diverge(a, b)
        self.assertEqual((d.smp, d.fields), (120, ['vz']))
        txt = trace_diff.describe(d, a, b)
        self.assertIn('smp=120', txt)
        self.assertIn('vz', txt)

    def test_per_field_first(self):
        sa, sb = make_steps(), make_steps()
        sb[10]['cy'] ^= 1
        sb[50]['px'] ^= 1
        sb[90]['rn'] += 1
        a, b = parsed(sa), parsed(sb)
        pf = trace_diff.per_field_first(a, b)
        self.assertEqual((pf['cy'][0], pf['px'][0], pf['rn'][0]), (10, 50, 90))
        self.assertIsNone(pf['vz'])

    def test_partial_flag(self):
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, 'a')
            with open(p, 'w') as f:
                f.write('\n'.join(render(make_steps(20), end=False)) + '\n')
            run = lambda *a: subprocess.run([sys.executable, os.path.join(os.path.dirname(__file__), 'trace_diff.py'), *a],
                                            capture_output=True, text=True)
            self.assertEqual(run(p, p).returncode, 2)
            self.assertEqual(run(p, p, '--partial').returncode, 0)

    def test_missing_step(self):
        sa, sb = make_steps(50), make_steps(50)[:30]
        a, b = parsed(sa), parsed(sb)
        d = must_diverge(a, b)
        self.assertEqual((d.smp, d.kind), (30, 'passo_faltante_em_b'))

    def test_info_fields_and_cadence_are_ignored(self):
        sa, sb = make_steps(), make_steps()
        for s in sb:  # outra cadencia: so campos informativos mudam
            s['f'] = s['smp'] + 1
            s['fs'] = 0
            s['ex'] = 1
            s['rt'] = 0x1000
        a, b = parsed(sa), parsed(sb)
        self.assertIsNone(trace_diff.first_divergence(a, b))

    def test_ignore_field(self):
        sa, sb = make_steps(), make_steps()
        sb[0]['rl'] ^= 1  # rand do boot no passo 0, um campo so
        a, b = parsed(sa), parsed(sb)
        self.assertEqual(must_diverge(a, b).fields, ['rl'])
        self.assertIsNone(trace_diff.first_divergence(a, b, frozenset({'rl'})))
        with tempfile.TemporaryDirectory() as d:
            pa, pb = os.path.join(d, 'a'), os.path.join(d, 'b')
            for p, st in ((pa, sa), (pb, sb)):
                with open(p, 'w') as f:
                    f.write('\n'.join(render(st)) + '\n')
            run = lambda *x: subprocess.run([sys.executable, os.path.join(os.path.dirname(__file__), 'trace_diff.py'), *x],
                                            capture_output=True, text=True)
            self.assertEqual(run(pa, pb).returncode, 1)
            r = run(pa, pb, '--ignore', 'rl')
            self.assertEqual(r.returncode, 0)
            self.assertIn('menos rl', r.stdout)
            self.assertEqual(run(pa, pb, '--ignore', 'zz').returncode, 2)

    def test_performance_and_determinism(self):
        sa, sb = make_steps(2580), make_steps(2580)
        sb[2500]['px'] ^= 4
        a, b = parsed(sa), parsed(sb)
        t0 = time.time()
        d1 = trace_diff.describe(must_diverge(a, b), a, b)
        d2 = trace_diff.describe(must_diverge(a, b), a, b)
        self.assertLess(time.time() - t0, 10)
        self.assertEqual(d1, d2)

    def test_cli_exit_codes(self):
        with tempfile.TemporaryDirectory() as d:
            paths = []
            for name, steps in (('a', make_steps(40)), ('b', make_steps(40)), ('c', make_steps(40))):
                if name == 'c':
                    steps[10]['on'] = 0x999
                p = os.path.join(d, name)
                with open(p, 'w') as f:
                    f.write('\n'.join(render(steps)) + '\n')
                paths.append(p)
            bad = os.path.join(d, 'bad')
            with open(bad, 'w') as f:
                f.write('\n'.join(render(make_steps(40), drop=3)) + '\n')
            run = lambda x, y: subprocess.run([sys.executable, os.path.join(os.path.dirname(__file__), 'trace_diff.py'), x, y],
                                              capture_output=True, text=True)
            self.assertEqual(run(paths[0], paths[1]).returncode, 0)
            r = run(paths[0], paths[2])
            self.assertEqual(r.returncode, 1)
            self.assertIn('smp=10', r.stdout)
            self.assertEqual(run(paths[0], bad).returncode, 2)


class ClassifyTests(unittest.TestCase):
    def go(self, mutate):
        sa, sb = make_steps(), make_steps()
        mutate(sb)
        a, b = parsed(sa), parsed(sb)
        d = must_diverge(a, b)
        return d, classify(d, a, b)

    def test_pad_changed_is_input(self):
        d, c = self.go(lambda s: s[60].update(x=s[60]['x'] + 1))
        self.assertEqual((d.smp, c['class']), (60, 'ENTRADA'))

    def test_extra_rand_is_rng(self):
        def m(s):
            for i in range(80, len(s)):
                s[i]['rn'] += 1
        d, c = self.go(m)
        self.assertEqual((d.smp, c['class']), (80, 'RNG'))

    def test_initial_flag_is_initial_state(self):
        d, c = self.go(lambda s: s[0].update(fl=0x11))
        self.assertEqual((d.smp, c['class']), (0, 'ESTADO_INICIAL'))

    def test_one_ulp_is_numeric(self):
        d, c = self.go(lambda s: s[90].update(vx=s[90]['vx'] + 1))
        self.assertEqual(c['class'], 'NUMERICA')

    def test_big_numeric_is_not_forced(self):
        d, c = self.go(lambda s: s[90].update(py=s[90]['py'] + 0x01000000))
        self.assertEqual(c['class'], 'PARCIAL')
        self.assertIn('NUMERICA_OU_LOGICA', c['candidates'])

    def test_state_before_position(self):
        d, c = self.go(lambda s: s[70].update(sm=9))
        self.assertEqual(c['class'], 'ORDEM_ESTADO')

    def test_ambiguous_is_partial(self):
        def m(s):
            s[70]['rn'] += 1
            s[70]['px'] += 0x10000
        d, c = self.go(m)
        self.assertEqual(c['class'], 'PARCIAL')
        self.assertIn('RNG', c['candidates'])

    def test_no_divergence(self):
        self.assertEqual(classify(None)['class'], 'SEM_DIVERGENCIA')


@unittest.skipUnless(shutil.which('gcc'), 'gcc ausente')
class CParityTests(unittest.TestCase):
    """paridade do sa1_trace_core.c com o Python (formato, hash rolante e FNV-1a de 64 bits)"""

    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.mkdtemp()
        cls.exe = os.path.join(cls.tmp, 'test_core')
        r = subprocess.run(['gcc', '-std=gnu89', '-Wall', '-Wextra', '-Werror', '-O2', '-o', cls.exe,
                            os.path.join(TRACE_C, 'sa1_trace_core.c'), os.path.join(TRACE_C, 'test_core.c'),
                            '-I' + TRACE_C], capture_output=True, text=True)
        assert r.returncode == 0, r.stderr

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def python_lines(self, n):
        lcg = [12345]

        def nxt():
            lcg[0] = (lcg[0] * 1103515245 + 12345) & 0xffffffff
            return lcg[0]
        out, h = [], 0
        for i in range(n):
            s = {'seq': i, 'smp': i, 'on': nxt(), 'l': nxt() & 0xff, 'r': nxt() & 0xffff,
                 'x': (nxt() & 0xffff) - 32768, 'y': (nxt() & 0xffff) - 32768}
            for k in ('px', 'py', 'pz', 'ax', 'ay', 'az', 'vx', 'vy', 'vz'):
                s[k] = nxt()
            s['md'], s['sm'], s['fl'] = nxt() & 0xff, nxt() & 0xff, nxt() & 0xffff
            for k in ('cx', 'cy', 'cz', 'ca', 'cb', 'cc'):
                s[k] = nxt()
            s['rn'], s['rs'], s['rl'] = nxt() & 0xfffff, nxt() & 3, nxt() & 0x7fff
            s['f'], s['fs'], s['ex'], s['rt'] = nxt() & 0xfff, nxt() & 1, nxt() & 1, nxt()
            h = tp.hash_step(h, s)
            out.append(tp.format_step(s, h))
        out.append(f'E seq={n} smp={n} h={h:08x}')
        return out

    def test_lines_match_python_exactly(self):
        c = subprocess.run([self.exe, '300'], capture_output=True, text=True).stdout.splitlines()
        self.assertEqual(c, self.python_lines(300))

    def test_c_output_passes_the_parser(self):
        c = subprocess.run([self.exe, '300'], capture_output=True, text=True).stdout.splitlines()
        lines = [f'#{k}={v}' for k, v in HEADER.items()] + c
        t = tp.parse_lines([l + '\n' for l in lines])
        self.assertEqual(len(t.steps), 300)

    def test_fnv64_of_real_recording(self):
        if not os.path.exists(K_SONIC):
            self.skipTest('k_sonic.bin ausente')
        out = subprocess.run([self.exe, 'fnv64', K_SONIC], capture_output=True, text=True).stdout.split()
        with open(K_SONIC, 'rb') as fh:
            data = fh.read()
        self.assertEqual(int(out[0]), len(data))
        self.assertEqual(out[1], f'{tp.fnv1a64(data):016x}')
        self.assertIn((len(data), out[1]), tp.KNOWN_RECORDINGS)

    def test_known_table_matches_all_six_files(self):
        d = os.path.dirname(K_SONIC)
        if not os.path.isdir(d):
            self.skipTest('instalacao ausente')
        for (size, h), name in tp.KNOWN_RECORDINGS.items():
            with open(os.path.join(d, name.lower()), 'rb') as fh:
                data = fh.read()
            self.assertEqual((len(data), f'{tp.fnv1a64(data):016x}'), (size, h), name)


class ImagePairTests(unittest.TestCase):
    """Alinhamento das imagens de 0,5 s: PC (passo smp) x dump do zeebx."""

    def test_pc_picture_name(self):
        self.assertEqual(make_images.pc_picture_name(0), 'pic-0242-t110.png')
        self.assertEqual(make_images.pc_picture_name(30), 'pic-0257-t140.png')
        self.assertEqual(make_images.pc_picture_name(600), 'pic-0542-t710.png')
        self.assertEqual(make_images.pc_picture_name(2550), 'pic-1517-t2660.png')

    def test_sample_steps_30(self):
        self.assertEqual(list(make_images.sample_steps(2580, 30)),
                         list(range(0, 2580, 30)))
        self.assertEqual(len(list(make_images.sample_steps(2580, 30))), 86)

    def test_zb_frame_for(self):
        self.assertEqual(make_images.zb_frame_for(0, 245), 245)
        self.assertEqual(make_images.zb_frame_for(300, 245), 395)
        self.assertEqual(make_images.zb_frame_for(600, 245), 545)
        self.assertEqual(make_images.zb_frame_for(2550, 245), 1520)

    def test_find_base_with_synthetic_dump(self):
        try:
            from PIL import Image
        except ImportError:
            self.skipTest('PIL ausente')

        tmp = tempfile.mkdtemp(prefix='demotrace_img_')
        self.addCleanup(shutil.rmtree, tmp, True)
        pc = os.path.join(tmp, 'pc')
        zb = os.path.join(tmp, 'zb')
        os.makedirs(pc)
        os.makedirs(zb)

        def tile(seed):
            im = Image.new('L', (16, 12))
            px = im.load()
            for y in range(12):
                for x in range(16):
                    px[x, y] = ((x * 7 + y * 13 + seed * 29) % 256)
            return im

        base = 20
        # zb frames: 00001..00060; frame zero-based i == base + smp//2 tem a cena do smp
        for i in range(60):
            tile(i).save(os.path.join(zb, f'{i + 1:05d}.bmp'))
        for smp in (30, 60):
            f = smp // 2 + 1
            name = f'pic-{242 + f - 1:04d}-t{110 + smp}.png'
            tile(base + smp // 2).save(os.path.join(pc, name))
        got = make_images.find_base(pc, zb, probes=(30, 60), guess=base)
        self.assertEqual(got, base)


if __name__ == '__main__':
    unittest.main(verbosity=1)
