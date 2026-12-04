#!/usr/bin/env python3
"""Remove containers de um ZPAK existente, sem precisar dos discos de origem.

  zpak_strip.py PAK NOME [NOME ...] [--dry-run]

Reescreve PAK com os demais containers (ordem, alinhamento e formato do write_zpak) por arquivo
temporario + os.replace: o PAK ganha inode novo e uma instalacao com hard link para ele nao muda.
Uso tipico: tirar ava_gtitle0.prs de build/zeebo/sa1_tex_en.pak sem regerar o pak com o disco USA
(extract_en_assets.py ja o exclui ao gerar). Sai com 1 se algum NOME nao estiver no pak.
"""
from __future__ import annotations

import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from build_tex_ptbr_pak import read_zpak  # noqa: E402
from extract_en_assets import write_zpak  # noqa: E402


def main() -> int:
    args = [a for a in sys.argv[1:] if a != '--dry-run']
    dry = '--dry-run' in sys.argv[1:]
    if len(args) < 2:
        print(__doc__)
        return 2
    path, names = args[0], [n.lower() for n in args[1:]]
    pak = read_zpak(path)
    missing = [n for n in names if n not in pak]
    for n in missing:
        print('ausente em %s: %s' % (path, n), file=sys.stderr)
    drop = [n for n in names if n in pak]
    if not drop:
        return 1 if missing else 0
    keep = [(k, v) for k, v in pak.items() if k not in drop]
    print('%s: %d containers -> %d (removendo %s)' % (path, len(pak), len(keep), ', '.join(drop)))
    if dry:
        return 1 if missing else 0
    cnt, sz = write_zpak(path, keep)
    print('gravado: %d containers, %d B' % (cnt, sz))
    return 1 if missing else 0


if __name__ == '__main__':
    raise SystemExit(main())
