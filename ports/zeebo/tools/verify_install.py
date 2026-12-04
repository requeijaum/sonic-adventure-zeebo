#!/usr/bin/env python3
"""Compara as instalacoes do fullset com o build, so leitura (nao escreve nem apaga nada).

  verify_install.py [--root ~/zeebo-roms-fullset] [--build build/zeebo] [--strict] [--json]

Para cada pasta `Sonic Adventure 1 (...)/mod/199258115` do fullset (arvore solta e pacote eNAND) confere,
contra o build: SHA-256 do modulo (sa1n.mod ou sa1g.mod) e se ele anuncia audio; carimbos dos overlays
(soltos ou dentro de sa1_ovl.pak); os tres .ztx (soltos ou dentro de sa1_bin.pak); os paks de textura; se
algum arquivo e hard link do build (um rebuild antigo o alteraria no lugar); e o tamanho de udata/ contra a
cota de 64 KB do console. Uma instalacao so e "do mesmo build" quando modulo E overlays batem: o jogo
recusa overlays com carimbo diferente do modulo.

Sai com 0 sempre, exceto com --strict: 1 se algum item estiver DIFERENTE ou AUSENTE.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_manifest as M  # noqa: E402

REPO = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
ID = '199258115'
UDATA_QUOTA = 64 * 1024
ZTX = ('ptbr.ztx', 'en.ztx', 'es.ztx')
TEX_PAKS = ('sa1_tex_ptbr.pak', 'sa1_tex_en.pak')


def sha(b: bytes) -> str:
    return hashlib.sha256(b).hexdigest()


def zpak_index(path: str) -> dict[str, tuple[int, int]]:
    with open(path, 'rb') as f:
        magic, cnt = struct.unpack('<II', f.read(8))
        out = {}
        for _ in range(cnt):
            raw = f.read(40)
            name = raw[:32].split(b'\0')[0].decode('ascii', 'replace')
            out[name] = struct.unpack_from('<II', raw, 32)
    return out


def zpak_read(path: str, entry: tuple[int, int], n: int | None = None) -> bytes:
    off, size = entry
    with open(path, 'rb') as f:
        f.seek(off)
        return f.read(size if n is None else min(n, size))


def inspect_layout(d: str, build: str) -> list[tuple[str, str, str]]:
    """Linhas (item, estado, detalhe); estado em OK / DIFERENTE / AUSENTE / INFO."""
    rows: list[tuple[str, str, str]] = []

    def add(item: str, state: str, detail: str = '') -> None:
        rows.append((item, state, detail))

    b_mod = os.path.join(build, 'sa1g.mod')
    b_audio = M.audio_state(b_mod)
    b_n, b_stamps = M.ovl_stamps(build)
    mod = next((os.path.join(d, n) for n in ('sa1n.mod', 'sa1g.mod') if os.path.isfile(os.path.join(d, n))), '')
    if not mod:
        add('modulo', 'AUSENTE', 'nem sa1n.mod nem sa1g.mod')
    else:
        same = os.path.isfile(b_mod) and sha(open(mod, 'rb').read()) == sha(open(b_mod, 'rb').read())
        add('modulo %s' % os.path.basename(mod), 'OK' if same else 'DIFERENTE',
            'audio %s (build: %s)' % (M.audio_state(mod), b_audio))

    # overlays: soltos ou dentro de sa1_ovl.pak
    stamps: dict[int, int] = {}
    n_ovl = 0
    pak = os.path.join(d, 'sa1_ovl.pak')
    if os.path.isfile(pak):
        for name, ent in zpak_index(pak).items():
            st = M.stamp_of(zpak_read(pak, ent, 80)) if name.endswith('.ovl') else None
            if st is not None:
                n_ovl += 1
                stamps[st] = stamps.get(st, 0) + 1
        where = 'em sa1_ovl.pak'
    else:
        n_ovl, stamps = M.ovl_stamps(d)
        where = 'soltos'
    if not n_ovl:
        add('overlays', 'AUSENTE', where)
    else:
        txt = ', '.join('0x%08x x%d' % (k, v) for k, v in sorted(stamps.items()))
        ok = stamps == b_stamps
        add('overlays %s' % where, 'OK' if ok else 'DIFERENTE',
            '%d com %s%s; build: %d com %s' % (n_ovl, txt, ' (MISTURADOS)' if len(stamps) > 1 else '', b_n,
                                               ', '.join('0x%08x' % k for k in sorted(b_stamps))))

    # traducoes: soltas ou dentro de sa1_bin.pak
    bin_pak = os.path.join(d, 'sa1_bin.pak')
    bin_idx = zpak_index(bin_pak) if os.path.isfile(bin_pak) else {}
    for name in ZTX:
        b_path = os.path.join(build, name)
        if not os.path.isfile(b_path):
            add(name, 'AUSENTE', 'o build nao tem')
            continue
        b_sha = sha(open(b_path, 'rb').read())
        loose = os.path.join(d, name)
        if os.path.isfile(loose):
            link = ' [hard link do build: um rebuild antigo o alteraria]' if os.path.samefile(loose, b_path) else ''
            add(name, 'OK' if sha(open(loose, 'rb').read()) == b_sha else 'DIFERENTE', 'solto' + link)
        elif name in bin_idx:
            add(name, 'OK' if sha(zpak_read(bin_pak, bin_idx[name])) == b_sha else 'DIFERENTE', 'dentro de sa1_bin.pak')
        else:
            add(name, 'AUSENTE', 'nem solto nem em sa1_bin.pak')

    for name in TEX_PAKS:
        b_path = os.path.join(build, name)
        inst = os.path.join(d, name)
        if not os.path.isfile(inst):
            add(name, 'AUSENTE', 'o build tem' if os.path.isfile(b_path) else 'nenhum dos dois tem')
        elif not os.path.isfile(b_path):
            add(name, 'INFO', 'instalado, mas o build nao tem')
        else:
            link = ' [hard link do build]' if os.path.samefile(inst, b_path) else ''
            add(name, 'OK' if sha(open(inst, 'rb').read()) == sha(open(b_path, 'rb').read()) else 'DIFERENTE', link.strip())

    ud = os.path.join(d, 'udata')
    if os.path.isdir(ud):
        total = sum(os.path.getsize(os.path.join(r, f)) for r, _, fs in os.walk(ud) for f in fs)
        add('udata/ (cota 64 KB)', 'OK' if total <= UDATA_QUOTA else 'DIFERENTE', '%d B (%.0f%%)' % (total, 100 * total / UDATA_QUOTA))
    else:
        add('udata/', 'INFO', 'nao existe')
    return rows


def layouts(root: str) -> list[tuple[str, str]]:
    out = []
    if os.path.isdir(root):
        for name in sorted(os.listdir(root)):
            d = os.path.join(root, name, 'mod', ID)
            if name.startswith('Sonic Adventure 1') and os.path.isdir(d):
                out.append((name, d))
    return out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument('--root', default=os.path.expanduser('~/zeebo-roms-fullset'))
    ap.add_argument('--build', default=os.path.join(REPO, 'build', 'zeebo'))
    ap.add_argument('--strict', action='store_true')
    ap.add_argument('--json', action='store_true')
    a = ap.parse_args()
    found = layouts(a.root)
    if not found:
        print('nenhuma instalacao "Sonic Adventure 1 (...)/mod/%s" em %s' % (ID, a.root), file=sys.stderr)
        return 2
    result = {name: inspect_layout(d, a.build) for name, d in found}
    bad = 0
    if a.json:
        print(json.dumps(result, ensure_ascii=False, indent=1))
    for name, rows in result.items():
        if not a.json:
            print('\n%s' % name)
        for item, state, detail in rows:
            if state in ('DIFERENTE', 'AUSENTE'):
                bad += 1
            if not a.json:
                print('  %-34s %-9s %s' % (item, state, detail))
    if not a.json:
        print('\n%d itens DIFERENTE/AUSENTE (compare com o build em %s)' % (bad, os.path.relpath(a.build, REPO) if a.build.startswith(REPO) else a.build))
    return 1 if (a.strict and bad) else 0


if __name__ == '__main__':
    raise SystemExit(main())
