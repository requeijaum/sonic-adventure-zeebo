#!/usr/bin/env python3
"""Manifesto do build: grava build/zeebo/.build_manifest (arquivo oculto: release.sh nao o copia).

Registra o que identifica um build: commit/arvore suja, flags, DEBUG_TITLE, se o modulo foi
compilado com audio (le a propria string do .mod, nao so o .flags), SHA-256 do .mod, das
traducoes e dos paks de textura, e os carimbos zovl_build_stamp dos overlays (mais de um valor =
overlays de builds diferentes misturados).

  build_manifest.py [--out-dir build/zeebo]      grava o manifesto e o imprime
  build_manifest.py --check-audio [--out-dir D]  sai com 1 se o sa1g.mod nao tem o audio ligado
"""
from __future__ import annotations

import argparse
import datetime
import hashlib
import os
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
AUDIO_ON = b'sa1z: audio ligado'
AUDIO_OFF = b'sa1z: audio DESLIGADO'


def sha256(path: str) -> str:
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            h.update(chunk)
    return h.hexdigest()


def audio_state(mod: str) -> str:
    if not os.path.isfile(mod):
        return 'ausente'
    data = open(mod, 'rb').read()
    on, off = AUDIO_ON in data, AUDIO_OFF in data
    return 'ligado' if on and not off else 'DESLIGADO' if off and not on else 'indeterminado'


def stamp_of(head: bytes) -> int | None:
    """zovl_build_stamp de um overlay OVL3/OVL4 a partir dos primeiros bytes; None se nao for overlay."""
    hdr = {b'OVL3': 48, b'OVL4': 76}.get(head[:4])
    if hdr is None or len(head) < hdr:
        return None
    return struct.unpack_from('<I', head, hdr - 4)[0]


def ovl_stamps(out: str) -> tuple[int, dict[int, int]]:
    stamps: dict[int, int] = {}
    n = 0
    for fn in sorted(os.listdir(out)):
        if not fn.endswith('.ovl'):
            continue
        st = stamp_of(open(os.path.join(out, fn), 'rb').read(80))
        if st is None:
            continue
        n += 1
        stamps[st] = stamps.get(st, 0) + 1
    return n, stamps


def git(*args: str) -> str:
    try:
        return subprocess.run(['git', '-C', REPO, *args], capture_output=True, text=True, check=True).stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return '?'


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument('--out-dir', default=os.path.join(REPO, 'build', 'zeebo'))
    ap.add_argument('--check-audio', action='store_true')
    a = ap.parse_args()
    out = os.path.abspath(a.out_dir)
    mod = os.path.join(out, 'sa1g.mod')
    if a.check_audio:
        st = audio_state(mod)
        if st != 'ligado':
            print('build_manifest: %s tem audio %s (release exige AUDIO=1)' % (mod, st), file=sys.stderr)
            return 1
        return 0

    def rd(name: str) -> str:
        p = os.path.join(out, name)
        return open(p).read().strip() if os.path.isfile(p) else '(ausente)'

    lines = [
        'data: %s' % datetime.datetime.now().astimezone().strftime('%Y-%m-%d %H:%M:%S %z'),
        'commit: %s (%d arquivos modificados/nao rastreados)' % (
            git('rev-parse', '--short', 'HEAD'), len([x for x in git('status', '--porcelain').splitlines() if x])),
        'flags: %s' % rd('.flags'),
        'debug_title: %s' % rd('.debug_title'),
        'audio no modulo: %s' % audio_state(mod),
    ]
    for name in ('sa1g.mod', 'ptbr.ztx', 'en.ztx', 'es.ztx', 'sa1_tex_ptbr.pak', 'sa1_tex_en.pak'):
        p = os.path.join(out, name)
        lines.append('%s: %s %d B' % (name, sha256(p), os.path.getsize(p)) if os.path.isfile(p) else '%s: (ausente)' % name)
    n, stamps = ovl_stamps(out)
    lines.append('overlays: %d, carimbos: %s%s' % (
        n, ', '.join('0x%08x x%d' % (k, v) for k, v in sorted(stamps.items())) or '-',
        ' (MISTURADOS)' if len(stamps) > 1 else ''))
    # risco de legendas (estimativa por metrica de fonte; ver audit_ptbr_lines.py)
    sys.path.insert(0, HERE)
    try:
        import audit_ptbr_lines as A
        s = A.summarize_files(os.path.join(out, 'ptbr.ztx'),
                              os.path.join(REPO, 'build', 'gen', 'src', 'system', 'util', 'font_widths.inc'))
    except Exception:  # noqa: BLE001 - o manifesto nunca deve derrubar o build
        s = None
    lines.append('legendas PT-BR (estimativa): %s' % (
        '%d entradas; %d com 3+ linhas, %d com 4+, %d com linha > 512 px, maximo %d linhas' % (
            s['entries'], s['ge3'], s['ge4'], s['over_px'], s['max_lines']) if s else 'indisponivel'))
    text = '\n'.join(lines) + '\n'
    with open(os.path.join(out, '.build_manifest'), 'w') as f:
        f.write(text)
    print(text, end='')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
