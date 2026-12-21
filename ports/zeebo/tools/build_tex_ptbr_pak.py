#!/usr/bin/env python3
"""Gera build/zeebo/sa1_tex_ptbr.pak: texturas PT-BR para lang=pt (consultado antes de sa1_tex_en.pak).

Para cada container do atlas (~/projects/sa1-ptbr-texture-atlas, SA1_PTBR_ATLAS) que o jogo JP carrega:
  base  = PVM do pak EN (sa1_tex_en.pak, ja normalizado p/ nomes/contagem do JP) ou, se nao houver, o arquivo JP;
  slot  = textura PT-BR (atlas img_ptbr, so se ptbr_status == differs_from_en) reencodada no formato do slot,
          senao a textura da base (EN quando existe: "sem PT-BR cai para EN").
Ids em ptbr_rejects.json (revisao: so arte) nao entram. Slots >= contagem JP e slots cuja dimensao difere da base sao ignorados (ficam no relatorio).
Containers sem nenhuma troca e que nao estao no pak EN nao entram (o jogo usa o arquivo normal).

Uso: python3 ports/zeebo/tools/build_tex_ptbr_pak.py [--out-dir build/zeebo] [--atlas DIR] [--force]
Saidas: <out-dir>/sa1_tex_ptbr.pak e <out-dir>/../sa1_tex_ptbr.report.json (fora de out-dir para nao entrar no sa1_bin.pak).
"""
from __future__ import annotations

import argparse
import collections
import json
import os
import struct
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pvr_encode as E  # noqa: E402
from extract_en_assets import TEX_EXCLUDE, ZPAK_MAGIC, build_pvm, parse_pvm, write_zpak  # noqa: E402

# O disco JP pede alguns PVRs por nomes que nao existem no atlas (que foi montado pelo disco US):
# mission_s_2min.pvr (Sonic) x mission_s_box2min_e; mission_a_afin x mission_a_fin_e;
# mission_g_aeme x mission_g_eme_e; etc. Sem o alias o arquivo nao entra no pak PT e o jogo cai
# no PVR JP solto (mission card em japones mesmo com lang=pt). Cada id abaixo foi conferido
# visualmente contra o PVR JP correspondente (texto/imagem). Os mission_g_b* (50 aneis) usam
# cartoes PT gerados localmente a partir da arte do mod PT, com texto novo em portugues.
ALIASES = {
    'mission_s_2min.pvr': 'mission_s_box2min_e__s000',
    'mission_s_2minh.pvr': 'mission_s_box25min_e__s000',
    'mission_s_3min.pvr': 'mission_s_box3min_e__s000',
    'mission_s_4min.pvr': 'mission_s_box4min_e__s000',
    'mission_s_4minh.pvr': 'mission_s_box45min_e__s000',
    'mission_s_5min.pvr': 'mission_s_box5min_e__s000',
    'mission_a_afin.pvr': 'mission_a_fin_e__s000',
    'mission_a_ahot.pvr': 'mission_a_hot_e__s000',
    'mission_a_atwi.pvr': 'mission_a_twin_e__s000',
    'mission_g_aeme.pvr': 'mission_g_eme_e__s000',
    'mission_g_afin.pvr': 'mission_g_fin_e__s000',
    'mission_g_ahot.pvr': 'mission_g_hot_e__s000',
    'mission_g_ared.pvr': 'mission_g_red_e__s000',
    'mission_g_awin.pvr': 'mission_g_win_e__s000',
    'mission_g_beme.pvr': 'mission_g_beme_e__s000',
    'mission_g_bfin.pvr': 'mission_g_bfin_e__s000',
    'mission_g_bhot.pvr': 'mission_g_bhot_e__s000',
    'mission_g_bred.pvr': 'mission_g_bred_e__s000',
    'mission_g_bwin.pvr': 'mission_g_bwin_e__s000',
}


def read_zpak(path: str) -> dict[str, bytes]:
    b = open(path, 'rb').read()
    magic, cnt = struct.unpack_from('<II', b, 0)
    assert magic == ZPAK_MAGIC, 'nao e ZPAK'
    out = {}
    for i in range(cnt):
        base = 8 + i * 40
        name = b[base:base + 32].split(b'\0')[0].decode('ascii')
        off, size = struct.unpack_from('<II', b, base + 32)
        out[name] = b[off:off + size]
    return out


class Prs:
    def __init__(self, prscomp: str):
        self.p = prscomp
        self.td = tempfile.mkdtemp(prefix='ptbrpak_')

    def _run(self, mode: str, data: bytes) -> bytes:
        i = os.path.join(self.td, 'in'); o = os.path.join(self.td, 'out')
        open(i, 'wb').write(data)
        if os.path.exists(o):
            os.remove(o)
        subprocess.run([self.p, mode, i, o], check=True, stdout=subprocess.DEVNULL)
        return open(o, 'rb').read()

    def d(self, data): return self._run('d', data)
    def c(self, data): return self._run('c', data)


def pvrt_info(chunk: bytes):
    _, size, pf, df, _, w, h = struct.unpack_from('<4sIBBHHH', chunk, 0)
    return pf, df, w, h


def main() -> int:
    ap = argparse.ArgumentParser()
    here = os.path.dirname(os.path.abspath(__file__))
    repo = os.path.abspath(os.path.join(here, '..', '..', '..'))
    ap.add_argument('--out-dir', default=os.path.join(repo, 'build', 'zeebo'))
    ap.add_argument('--atlas', default=os.environ.get('SA1_PTBR_ATLAS', os.path.expanduser('~/projects/sa1-ptbr-texture-atlas')))
    ap.add_argument('--force', action='store_true')
    ap.add_argument('--exclude', default='', help='containers JP (ex.: AVA_GTITLE0.PRS,AVA_TITLE.PRS) que ficam fora do pak')
    a = ap.parse_args()
    out_dir = os.path.abspath(a.out_dir)
    dst = os.path.join(out_dir, 'sa1_tex_ptbr.pak')
    if os.path.isfile(dst) and not a.force:
        print('sa1_tex_ptbr.pak ja existe (use --force)'); return 0
    prscomp = os.path.join(out_dir, 'game', 'prscomp')
    if not os.path.isfile(prscomp):
        subprocess.run(['gcc', '-O2', os.path.join(repo, 'ports/zeebo/tools/prscomp.c'), os.path.join(repo, 'ports/zeebo/assets/prs.c'),
                        '-I' + os.path.join(repo, 'ports/zeebo/assets'), '-o', prscomp], check=True)
    prs = Prs(prscomp)
    en_pak_path = os.path.join(out_dir, 'sa1_tex_en.pak')
    en_pak = read_zpak(en_pak_path) if os.path.isfile(en_pak_path) else {}
    if not en_pak:
        print('AVISO: sa1_tex_en.pak ausente; sem fallback EN (slots sem PT-BR ficam como o JP)', file=sys.stderr)

    atlas = json.load(open(os.path.join(a.atlas, 'report.json')))['textures']
    rej_path = os.path.join(a.atlas, 'ptbr_rejects.json')   # ids revisados como "so arte" (nao entram)
    rejects = json.load(open(rej_path)) if os.path.isfile(rej_path) else {}
    groups: dict[str, list[dict]] = collections.OrderedDict()
    for x in atlas:
        if x.get('jp_container'):
            groups.setdefault(x['jp_container'], []).append(x)
    by_id = {x['id']: x for x in atlas}
    aliases_used = {}
    for jp_file, atlas_id in ALIASES.items():
        x = by_id.get(atlas_id)
        if x is None:
            print('AVISO: alias %s -> %s nao existe no atlas' % (jp_file, atlas_id), file=sys.stderr)
            continue
        key = jp_file.upper()
        if key in groups:
            continue
        groups[key] = [x]
        aliases_used[jp_file] = atlas_id

    items: list[tuple[str, bytes]] = []
    report = {'containers': {}, 'skipped_containers': {}, 'aliases': aliases_used}
    # AVA_GTITLE0: a versao EN tem outro layout de logo; com o codigo JP o titulo sai corrompido (visto no zeebx)
    excl = set(TEX_EXCLUDE) | {e.strip().lower() for e in a.exclude.split(',') if e.strip()}
    for jp_name, xs in groups.items():
        key = jp_name.lower()
        if key in excl:
            report['skipped_containers'][jp_name] = 'excluido (--exclude)'
            continue
        jp_path = os.path.join(out_dir, key)
        if not os.path.isfile(jp_path):
            report['skipped_containers'][jp_name] = 'sem arquivo JP em build/zeebo'
            continue
        todo = [x for x in xs if x.get('ptbr_status') == 'differs_from_en' and x.get('img_ptbr') and x['id'] not in rejects]
        in_en = key in en_pak
        if not todo and not in_en:
            report['skipped_containers'][jp_name] = 'sem PT-BR e sem EN'
            continue
        rows = []
        if key.endswith('.prs'):
            base_blob = prs.d(en_pak[key] if in_en else open(jp_path, 'rb').read())
            parsed = parse_pvm(base_blob)
            if not parsed:
                report['skipped_containers'][jp_name] = 'PVM ilegivel'; continue
            flags, hdr, pvrs = parsed
            pvrs = list(pvrs)
            # GBIX: o codigo do jogo acha texturas compartilhadas (ex.: botoes do pause em CON_REGULAR/GAMEOVER)
            # pelo indice global do PVM JP; o pak EN guarda o GBIX US, e o botao some. Restaura o do JP.
            jp_parsed = parse_pvm(prs.d(open(jp_path, 'rb').read()))
            if jp_parsed and (jp_parsed[0] & 1) and (flags & 1) and jp_parsed[0] == flags:
                for i in range(min(len(jp_parsed[1]), len(hdr))):
                    if len(hdr[i]) == len(jp_parsed[1][i]):
                        hdr[i][-4:] = jp_parsed[1][i][-4:]
            for x in todo:
                s = x['slot']
                r = {'slot': s, 'id': x['id']}
                if s >= len(pvrs):
                    r['result'] = 'ignorado: slot >= contagem JP'; rows.append(r); continue
                pf, df, w, h = pvrt_info(pvrs[s])
                if (w, h) != (x['width_en'], x['height_en']):
                    r['result'] = 'ignorado: base %dx%d != atlas %dx%d' % (w, h, x['width_en'], x['height_en']); rows.append(r); continue
                img = np.asarray(Image.open(os.path.join(a.atlas, x['img_ptbr'])).convert('RGBA'))
                pvrs[s] = E.encode_pvrt(img, pf, df)
                r['result'] = 'ptbr'; r['pf'] = pf; r['df'] = df; rows.append(r)
            blob = prs.c(build_pvm(flags, hdr, pvrs))
        else:  # .pvr solto: [GBIX] + PVRT
            raw = open(jp_path, 'rb').read()
            at = raw.find(b'PVRT')
            pf, df, w, h = pvrt_info(raw[at:])
            size = struct.unpack_from('<I', raw, at + 4)[0]
            x = todo[0] if todo else None
            if x is None or len(xs) != 1:
                report['skipped_containers'][jp_name] = 'pvr solto sem PT-BR'; continue
            r = {'slot': 0, 'id': x['id']}
            if (w, h) != (x['width_en'], x['height_en']):
                r['result'] = 'ignorado: base %dx%d != atlas %dx%d' % (w, h, x['width_en'], x['height_en']); rows.append(r)
                report['containers'][jp_name] = rows; continue
            img = np.asarray(Image.open(os.path.join(a.atlas, x['img_ptbr'])).convert('RGBA'))
            blob = raw[:at] + E.encode_pvrt(img, pf, df) + raw[at + 8 + size:]
            r['result'] = 'ptbr'; r['pf'] = pf; r['df'] = df; rows.append(r)
        report['containers'][jp_name] = rows
        if any(r['result'] == 'ptbr' for r in rows) or in_en:
            items.append((key, blob))
        else:
            report['skipped_containers'][jp_name] = 'nenhuma troca aplicada'
    cnt, sz = write_zpak(dst, items)
    n_ptbr = sum(1 for rs in report['containers'].values() for r in rs if r['result'] == 'ptbr')
    n_skip = sum(1 for rs in report['containers'].values() for r in rs if r['result'] != 'ptbr')
    report['summary'] = {'containers_no_pak': cnt, 'bytes': sz, 'slots_ptbr': n_ptbr, 'slots_ignorados': n_skip}
    json.dump(report, open(os.path.join(os.path.dirname(out_dir), 'sa1_tex_ptbr.report.json'), 'w'), indent=1, ensure_ascii=False)
    print('sa1_tex_ptbr.pak: %d containers, %.2f MiB, %d slots PT-BR, %d ignorados' % (cnt, sz / 1048576, n_ptbr, n_skip))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
