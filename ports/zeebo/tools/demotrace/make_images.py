#!/usr/bin/env python3
"""Gera pares de imagens de 0,5 s da demo 1: PC x dump do zeebx.

O PC gravou um PNG por quadro (play --headless --pictures): o quadro f da demo
(f = smp//2 + 1, 2 passos por quadro a 30 fps) vira PC/pic-NNNN-tTICK.png com
NNNN = 242 + f - 1 e TICK = 110 + smp.  O dump do zeebx (--dump-gl) tem um BMP
por SwapBuffers; o arquivo (1-based) da cena do passo smp e base + 1 + smp//2,
com base = 245 para a captura alinhada (o minimo de erro cai no indice previsto
para smp 300/600/900/1200/1500/1800/2100; ver RESULTADOS).

Uso:
  python3 make_images.py --pc-dir PICS --zb-dir DUMP --out DIR
                         [--step 30] [--total 2580] [--base auto|N]
                         [--zb-serial SERIAL]
"""
from __future__ import annotations

import argparse
import os
import shutil
import sys

try:
    from PIL import Image, ImageChops, ImageStat
except ImportError:  # pragma: no cover
    Image = None

PC_FRAME0 = 242
PC_TICK0 = 110
ZB_BASE_DEFAULT = 245


def pc_picture_name(smp: int) -> str:
    """Nome do PNG do PC que contem o passo smp (amostras pares de 30)."""
    return 'pic-%04d-t%d.png' % (PC_FRAME0 + smp // 2, PC_TICK0 + smp)


def sample_steps(total: int, step: int = 30):
    """Passos amostrados: 0, step, 2*step, ... < total (2580, 30 -> 86)."""
    return range(0, total, step)


def zb_frame_for(smp: int, base: int = ZB_BASE_DEFAULT) -> int:
    """Indice zero-based do BMP do dump que mostra o passo smp."""
    return base + smp // 2


def _small(path: str):
    im = Image.open(path)
    if im.mode != 'RGB':
        im = im.convert('RGB')
    return im.convert('L').resize((80, 60), Image.BILINEAR)


def _mean_abs_diff(a, b) -> float:
    return ImageStat.Stat(ImageChops.difference(a, b)).mean[0]


def _zb_files(zb_dir: str):
    return sorted(f for f in os.listdir(zb_dir) if f.lower().endswith('.bmp'))


def find_base(pc_dir: str, zb_dir: str, probes=(300, 900, 1500, 1800),
              guess: int = ZB_BASE_DEFAULT, window: int = 40) -> int:
    """Descobre a base alinhando imagens PC de sonda contra o dump do zeebx.

    Exige que todas as sondas disponiveis apontem para a mesma base; levanta
    ValueError escolhendo o melhor resultado de cada sonda.
    """
    if Image is None:
        raise RuntimeError('PIL ausente: instale Pillow para gerar as imagens')
    files = _zb_files(zb_dir)
    bases = []
    details = []
    for smp in probes:
        p = os.path.join(pc_dir, pc_picture_name(smp))
        if not os.path.exists(p):
            continue
        target = _small(p)
        pred = guess + smp // 2
        lo = max(0, pred - window)
        hi = min(len(files), pred + window + 1)
        if lo >= hi:
            continue
        scored = sorted(
            (_mean_abs_diff(_small(os.path.join(zb_dir, files[i])), target), i)
            for i in range(lo, hi)
        )
        best_d, best_i = scored[0]
        second_d = scored[1][0] if len(scored) > 1 else float('inf')
        base = best_i - smp // 2
        bases.append(base)
        details.append((smp, best_i, round(best_d, 2), round(second_d, 2), base))
    if not bases:
        raise ValueError('nenhuma imagem PC de sonda encontrada em %s' % pc_dir)
    # Fatia de cena repetitiva pode dar minimo em outro instante (ex.: a sonda
    # de smp=900 no dump real): so votam as sondas com minimo inequivoco.
    confident = [b for (smp, i, d, d2, b) in details if d < 30.0 and d2 >= d * 1.2]
    if not confident:
        raise ValueError('sondas sem minimo confiavel: %r' % (details,))
    if len(set(confident)) != 1:
        raise ValueError('sondas discordam da base: %r' % (details,))
    return confident[0]


def make_pairs(pc_dir: str, zb_dir: str, out_dir: str, total: int = 2580,
               step: int = 30, base=ZB_BASE_DEFAULT):
    """Copia os pares alinhados e grava index.tsv; devolve as linhas."""
    if Image is None:
        raise RuntimeError('PIL ausente: instale Pillow para gerar as imagens')
    if base == 'auto' or base is None:
        base = find_base(pc_dir, zb_dir)
    else:
        base = int(base)
    files = _zb_files(zb_dir)
    os.makedirs(out_dir, exist_ok=True)
    rows = []
    for smp in sample_steps(total, step):
        pc_name = pc_picture_name(smp)
        pc_path = os.path.join(pc_dir, pc_name)
        idx = zb_frame_for(smp, base)
        if not os.path.exists(pc_path):
            raise ValueError('PNG do PC ausente: %s' % pc_path)
        if idx < 0 or idx >= len(files):
            raise ValueError('dump do zeebx nao cobre smp=%d (indice %d, tem %d)'
                             % (smp, idx, len(files)))
        zb_name = files[idx]
        zb_path = os.path.join(zb_dir, zb_name)
        out_pc = os.path.join(out_dir, 'pc_%04d.png' % smp)
        out_zb = os.path.join(out_dir, 'zb_%04d.bmp' % smp)
        shutil.copyfile(pc_path, out_pc)
        shutil.copyfile(zb_path, out_zb)
        d = _mean_abs_diff(_small(pc_path), _small(zb_path))
        rows.append((smp, PC_FRAME0 + smp // 2, PC_TICK0 + smp, zb_name, round(d, 2)))
    with open(os.path.join(out_dir, 'index.tsv'), 'w') as fh:
        fh.write('smp\tframe_pc\tpic_number\tzb_file\tdiff\n')
        for smp, pic, tick, zb_name, d in rows:
            fh.write('%d\t%d\t%d\t%s\t%.2f\n' % (smp, pic, tick, zb_name, d))
    return base, rows


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--pc-dir', required=True)
    ap.add_argument('--zb-dir', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--step', type=int, default=30)
    ap.add_argument('--total', type=int, default=2580)
    ap.add_argument('--base', default='auto')
    ap.add_argument('--zb-serial', default=None)
    a = ap.parse_args(argv)
    if a.zb_serial and os.path.exists(a.zb_serial):
        txt = open(a.zb_serial, errors='ignore').read()
        if 'demo attract = 1' not in txt:
            print('AVISO: serial sem "demo attract = 1"', file=sys.stderr)
    base, rows = make_pairs(a.pc_dir, a.zb_dir, a.out, a.total, a.step, a.base)
    diffs = [r[4] for r in rows]
    print('base=%d pares=%d smp %d..%d diff min/med/max %.2f/%.2f/%.2f'
          % (base, len(rows), rows[0][0], rows[-1][0],
             min(diffs), sorted(diffs)[len(diffs) // 2], max(diffs)))
    print(os.path.join(a.out, 'index.tsv'))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
