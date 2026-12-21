#!/usr/bin/env python3
"""Verifica build/zeebo/sa1_tex_ptbr.pak contra o decoder C real do port (assets/pvr.c).

Checa: (1) mesma contagem/nomes de slots do PVM base (pak EN ou JP); (2) todo PVRT decodifica;
(3) slots trocados batem com a imagem PT-BR do atlas (erro medio); (4) gera contact sheets (--sheets DIR).
Uso: python3 ports/zeebo/tools/verify_tex_ptbr_pak.py [--out-dir build/zeebo] [--atlas DIR] [--sheets DIR]
Sai com codigo != 0 se houver falha estrutural.
"""
from __future__ import annotations

import argparse
import json
import os
import struct
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from build_tex_ptbr_pak import Prs, read_zpak  # noqa: E402
from extract_en_assets import TEX_EXCLUDE, parse_pvm  # noqa: E402

REPO = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
ASSETS = os.path.join(REPO, 'ports', 'zeebo', 'assets')


def names(hdr, flags):
    return [bytes(h[2:30]).split(b'\0')[0].decode('ascii', 'ignore').lower() if flags & 8 else '' for h in hdr]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument('--out-dir', default=os.path.join(REPO, 'build', 'zeebo'))
    ap.add_argument('--atlas', default=os.environ.get('SA1_PTBR_ATLAS', os.path.expanduser('~/projects/sa1-ptbr-texture-atlas')))
    ap.add_argument('--sheets', default='')
    a = ap.parse_args()
    out = os.path.abspath(a.out_dir)
    td = tempfile.mkdtemp(prefix='verptbr_')
    exe = os.path.join(td, 'pvr_dump')
    subprocess.run(['gcc', '-O1', '-o', exe, os.path.join(REPO, 'ports/zeebo/tests/pvr_dump.c'),
                    os.path.join(ASSETS, 'pvr.c'), '-I' + ASSETS], check=True)

    def c_decode(chunk: bytes):
        p = os.path.join(td, 'c.pvrt'); o = os.path.join(td, 'c.rgba')
        open(p, 'wb').write(chunk)
        if subprocess.run([exe, p, o]).returncode != 0:
            return None
        b = open(o, 'rb').read(); w, h = struct.unpack_from('<II', b, 0)
        return np.frombuffer(b[8:], dtype=np.uint8).reshape(h, w, 4)

    prs = Prs(os.path.join(out, 'game', 'prscomp'))
    pt = read_zpak(os.path.join(out, 'sa1_tex_ptbr.pak'))
    en = read_zpak(os.path.join(out, 'sa1_tex_en.pak')) if os.path.isfile(os.path.join(out, 'sa1_tex_en.pak')) else {}
    rep = json.load(open(os.path.join(os.path.dirname(out), 'sa1_tex_ptbr.report.json')))
    atlas = {x['id']: x for x in json.load(open(os.path.join(a.atlas, 'report.json')))['textures']}
    jp_to_rows = rep['containers']
    errs = []; mae_all = []; sheets = []; warns = []
    # containers que nao podem estar em nenhum dos dois paks (hoje: o titulo, que sai corrompido com o codigo JP)
    for name, why in TEX_EXCLUDE.items():
        for label, pak in (('sa1_tex_ptbr.pak', pt), ('sa1_tex_en.pak', en)):
            if name in pak:
                errs.append('%s contem %s, que deve ficar fora (%s)' % (label, name, why))
    for jp_file in rep.get('aliases', {}):
        if jp_file.lower() not in pt:
            errs.append('alias %s ausente do sa1_tex_ptbr.pak' % jp_file)

    def gbix_diffs(blob, key):
        """Indices dos slots cujo GBIX difere do PVM JP do mesmo container (a regra do builder:
        so compara quando os dois tem GBIX e as mesmas flags). None = nao comparavel."""
        jp_path = os.path.join(out, key)
        if not os.path.isfile(jp_path):
            return None
        jp = parse_pvm(prs.d(open(jp_path, 'rb').read()))
        cur = parse_pvm(prs.d(blob))
        if not jp or not cur or not (jp[0] & 1) or not (cur[0] & 1) or jp[0] != cur[0]:
            return None
        return [i for i in range(min(len(jp[1]), len(cur[1])))
                if len(cur[1][i]) == len(jp[1][i]) and bytes(cur[1][i][-4:]) != bytes(jp[1][i][-4:])]

    for key, blob in pt.items():
        jp_name = next((k for k in jp_to_rows if k.lower() == key), None) or next(
            (k for k in rep['skipped_containers'] if k.lower() == key), key.upper())
        if key.endswith('.prs'):
            base_blob = prs.d(en[key] if key in en else open(os.path.join(out, key), 'rb').read())
            bf, bh, bp = parse_pvm(base_blob)
            pf, ph, pp = parse_pvm(prs.d(blob))
            if names(ph, pf) != names(bh, bf) or len(pp) != len(bp):
                errs.append('%s: slots/nomes divergem da base (%d vs %d)' % (key, len(pp), len(bp)))
                continue
            gd = gbix_diffs(blob, key)
            if gd is None:
                warns.append('%s: GBIX nao comparavel com o JP (flags diferentes ou arquivo JP ausente)' % key)
            elif gd:
                errs.append('%s: GBIX diverge do PVM JP nos slots %s (botoes compartilhados somem no jogo)' % (key, gd[:8]))
            chunks = pp
        else:
            raw = blob; at = raw.find(b'PVRT'); sz = struct.unpack_from('<I', raw, at + 4)[0]
            chunks = [raw[at:at + 8 + sz]]
        rows = {r['slot']: r for r in jp_to_rows.get(jp_name, []) if r['result'] == 'ptbr'}
        for i, ch in enumerate(chunks):
            dec = c_decode(ch)
            if dec is None:
                errs.append('%s[%d]: decoder C recusou o PVRT' % (key, i)); continue
            if i in rows:
                x = atlas[rows[i]['id']]
                ref = np.asarray(Image.open(os.path.join(a.atlas, x['img_ptbr'])).convert('RGBA')).astype(int)
                if ref.shape != dec.shape:
                    errs.append('%s[%d]: dimensao %s != %s' % (key, i, dec.shape, ref.shape)); continue
                m = float(np.abs(ref[..., :3] * (ref[..., 3:] > 0) - dec[..., :3].astype(int) * (ref[..., 3:] > 0)).mean())
                mae_all.append(m)
                if m > 12:
                    errs.append('%s[%d] %s: erro medio alto %.1f' % (key, i, x['id'], m))
                sheets.append((x['id'], x['img_en'], dec))
    if a.sheets and sheets:
        os.makedirs(a.sheets, exist_ok=True)
        per = 12
        for n in range(0, len(sheets), per):
            part = sheets[n:n + per]
            W = Image.new('RGB', (1500, per * 110 + 10), (60, 60, 60)); d = ImageDraw.Draw(W); y = 0
            for sid, enp, dec in part:
                e = Image.open(os.path.join(a.atlas, enp)).convert('RGBA'); p = Image.fromarray(dec, 'RGBA')
                f = min(1.0, 100 / max(e.height, 1), 640 / max(e.width, 1))
                e = e.resize((max(1, int(e.width * f)), max(1, int(e.height * f)))); p = p.resize(e.size)
                d.text((2, y), sid, fill=(255, 255, 0)); W.paste(e, (2, y + 12), e); W.paste(p, (760, y + 12), p); y += 110
            W.save(os.path.join(a.sheets, 'pak_%02d.png' % (n // per)))
    print('itens: %d | slots PT-BR verificados: %d | erro medio max %.2f | falhas: %d' %
          (len(pt), len(mae_all), max(mae_all) if mae_all else 0, len(errs)))
    for e in errs[:30]:
        print('  FALHA', e)
    for w in warns[:10]:
        print('  AVISO', w)
    # o pak EN (so informativo: ele e regenerado com o disco USA por extract_en_assets.py)
    en_bad = {k: gbix_diffs(v, k) for k, v in en.items() if k.endswith('.prs')}
    en_bad = {k: v for k, v in en_bad.items() if v}
    if en_bad:
        print('  AVISO sa1_tex_en.pak: %d containers com GBIX diferente do JP (%d slots); regere com o disco USA '
              '(extract_en_assets.py ja restaura o GBIX): %s' % (len(en_bad), sum(len(v) for v in en_bad.values()),
                                                               ', '.join(sorted(en_bad)[:6])))
    return 1 if errs else 0


if __name__ == '__main__':
    raise SystemExit(main())
