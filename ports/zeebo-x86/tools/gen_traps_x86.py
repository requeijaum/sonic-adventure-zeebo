#!/usr/bin/env python3
"""gen_traps_x86.py SAIDA.c LINK.err OBJ... — o que nenhum objeto define vira armadilha (x86).

Como tools/gen_traps.py do ARM: nome indefinido chamado por rel32 vira funcao que loga o nome uma vez e devolve 0;
os demais (dados) viram 512 bytes de zeros. A lista vem das mensagens 'undefined reference to `X'' de um
link de teste (LINK.err), entao so entra o que nem as bibliotecas do mingw resolvem. A distincao funcao/dado vem
das relocacoes COFF (IMAGE_REL_I386_REL32 = chamada/jmp)."""
import re
import struct
import sys

out, errlog, objs = sys.argv[1], sys.argv[2], sys.argv[3:]
missing = set(re.findall(r"undefined reference to [`'\u2018]([A-Za-z0-9_@.$]+)[`'\u2019]", open(errlog, errors="replace").read()))
want = {"_" + n for n in missing}


def called(path):
    d = open(path, "rb").read()
    if len(d) < 20 or struct.unpack_from("<H", d, 0)[0] != 0x14C:
        return set()
    nsec, symoff, nsym = struct.unpack_from("<H", d, 2)[0], struct.unpack_from("<I", d, 8)[0], struct.unpack_from("<I", d, 12)[0]
    optsz = struct.unpack_from("<H", d, 16)[0]
    strtab = symoff + nsym * 18

    def name_of(i):
        o = symoff + i * 18
        if d[o:o + 4] == b"\0\0\0\0":
            off = struct.unpack_from("<I", d, o + 4)[0]
            s = strtab + off
            return d[s:d.index(b"\0", s)].decode("latin1")
        return d[o:o + 8].rstrip(b"\0").decode("latin1")

    hit = set()
    secs = 20 + optsz
    for k in range(nsec):
        h = secs + 40 * k
        nrel = struct.unpack_from("<H", d, h + 32)[0]
        roff = struct.unpack_from("<I", d, h + 24)[0]
        for r in range(nrel):
            va, si, ty = struct.unpack_from("<IIH", d, roff + 10 * r)
            if ty == 0x14:
                n = name_of(si)
                if n in want:
                    hit.add(n)
    return hit


calls = set()
for o in objs:
    calls |= called(o)
funcs = sorted(n[1:] for n in calls)
data = sorted(n for n in missing if "_" + n not in calls)
with open(out, "w") as fh:
    fh.write("/* gerado por gen_traps_x86.py: nomes que nenhum objeto define */\n")
    fh.write("void zlog(const char *what, const char *name, int value);\n\n")
    for n in funcs:
        fh.write(f'int {n}(void) {{ static int seen; if (!seen) {{ seen = 1; zlog("trap", "{n}", (int)__builtin_return_address(0)); }} return 0; }}\n')
    for n in data:
        fh.write(f"unsigned char {n}[512] __attribute__((aligned(32)));\n")
print(f"armadilhas: {len(funcs)} funcoes, {len(data)} dados (de {len(missing)} indefinidos)")
