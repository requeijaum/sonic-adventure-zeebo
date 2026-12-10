#!/usr/bin/env python3
"""Lê arquivos de uma trilha de dados bruta (2352 B/setor, modo 1) de GD-ROM e compara o SHA-256 com a instalação.

  g0_check_recordings.py TRILHA.bin [INSTALADO_DIR]
Só leitura. Imprime, por K_*.BIN: tamanho e SHA-256 no disco e no diretório instalado.
"""
import hashlib
import struct
import sys
from pathlib import Path

BASE = 45000  # LBA do início da trilha 3 no GD-ROM; os extentes do ISO 9660 são absolutos
SEC = 2352
HDR = 16  # sincronismo (12) + endereço (4); modo 1 tem 2048 B de dados em seguida


def sector(f, n):
    f.seek((n - BASE) * SEC + HDR if n >= BASE else n * SEC + HDR)
    return f.read(2048)


def read_extent(f, lba, size):
    out = bytearray()
    n = 0
    while len(out) < size:
        out += sector(f, lba + n)
        n += 1
    return bytes(out[:size])


def walk(f, lba, size, prefix=''):
    data = read_extent(f, lba, size)
    i = 0
    while i < len(data):
        ln = data[i]
        if ln == 0:
            i = (i // 2048 + 1) * 2048
            continue
        rec = data[i:i + ln]
        elba = struct.unpack('<I', rec[2:6])[0]
        esize = struct.unpack('<I', rec[10:14])[0]
        flags = rec[25]
        name = rec[33:33 + rec[32]].decode('latin1')
        i += ln
        if name in ('\x00', '\x01'):
            continue
        name = name.split(';')[0]
        if flags & 2:
            yield from walk(f, elba, esize, prefix + name + '/')
        else:
            yield prefix + name, elba, esize


def main():
    track = Path(sys.argv[1])
    inst = Path(sys.argv[2]) if len(sys.argv) > 2 else None
    with open(track, 'rb') as f:
        pvd = sector(f, 16)
        assert pvd[1:6] == b'CD001', f'sem descritor ISO 9660 no setor 16: {pvd[:8]!r}'
        root = pvd[156:190]
        rlba = struct.unpack('<I', root[2:6])[0]
        rsize = struct.unpack('<I', root[10:14])[0]
        files = {n.upper().rsplit('/', 1)[-1]: (l, s) for n, l, s in walk(f, rlba, rsize)}  # os arquivos ficam em SONICADV/
        print('arquivos no disco:', len(files))
        for n in ('K_SONIC.BIN', 'K_MILES.BIN', 'K_KNUCK.BIN', 'K_AMY.BIN', 'K_E102.BIN', 'K_BIG.BIN'):
            if n not in files:
                print(n, 'AUSENTE no disco')
                continue
            l, s = files[n]
            d = read_extent(f, l, s)
            line = f'{n}: disco {s} B sha256 {hashlib.sha256(d).hexdigest()}'
            if inst:
                m = [p for p in inst.iterdir() if p.name.upper() == n]
                if m:
                    b = m[0].read_bytes()
                    line += f' | instalado {len(b)} B ' + ('IGUAL' if b == d else 'DIFERENTE')
                else:
                    line += ' | instalado AUSENTE'
            print(line)


if __name__ == '__main__':
    main()
