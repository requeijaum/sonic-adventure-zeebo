#!/usr/bin/env python3
"""alias_x86.py OBJ NOVO=ALVO... — cria NOVO como simbolo global na mesma secao/offset de ALVO (nomes C).

Substitui 'ld --defsym=NOVO=ALVO' do game.mk: no PE o defsym vira valor absoluto sem relocacao de base e quebra
quando o simulador carrega a DLL fora da base preferida. Um simbolo de secao (objcopy --add-symbol) relocaliza."""
import re
import subprocess
import sys

obj, pairs = sys.argv[1], sys.argv[2:]
tab = subprocess.run(["i686-w64-mingw32-objdump", "-t", obj], capture_output=True, text=True).stdout
hdr = subprocess.run(["i686-w64-mingw32-objdump", "-h", obj], capture_output=True, text=True).stdout
secs = {}
for line in hdr.splitlines():
    f = line.split()
    if len(f) >= 3 and f[0].isdigit():
        secs[int(f[0]) + 1] = f[1]  # objdump -h conta de 0; (sec N) do -t conta de 1
add = []
for pr in pairs:
    new, tgt = pr.split("=")
    m = re.search(r"\(sec\s+(\d+)\)\(fl [^)]*\)\(ty\s+\w+\)\(scl\s+\d+\) \(nx \d+\) 0x([0-9a-f]+) _" + re.escape(tgt) + r"$", tab, re.M)
    if not m:
        print(f"alias_x86: {tgt} nao definido em {obj}", file=sys.stderr)
        continue
    add.append(f"--add-symbol=_{new}={secs[int(m.group(1))]}:0x{m.group(2)},global")
if add:
    subprocess.run(["i686-w64-mingw32-objcopy"] + add + [obj], check=True)
print("alias:", len(add))
