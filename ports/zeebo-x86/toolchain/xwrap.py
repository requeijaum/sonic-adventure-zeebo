#!/usr/bin/env python3
"""Toolchain falso: o game.mk/Makefile do port chamam arm-none-eabi-{gcc,ld,nm,objcopy,readelf};
estes shims (symlinks para este arquivo) traduzem a chamada para i686-w64-mingw32-* e deixam o resto do
pipeline (rebase ZDC, patched, programas, gen_dups) rodar igual para x86.

Diferenca que importa: i686 PE poe '_' na frente dos simbolos C. O shim de nm tira esse '_' da saida e os
de objcopy/ld/defsym o colocam nos nomes que recebem, entao os scripts Python e as receitas do make
continuam falando em nomes C ("njDrawSprite3D", nao "_njDrawSprite3D").
"""
import os
import re
import subprocess
import sys

P = "i686-w64-mingw32-"
name = os.path.basename(sys.argv[0])
tool = name.split("arm-none-eabi-", 1)[-1]
args = sys.argv[1:]


def run(cmd, capture=False):
    if capture:
        return subprocess.run(cmd, capture_output=True, text=True)
    sys.exit(subprocess.call(cmd))


def us(sym):
    return "_" + sym if sym and not sym.startswith("@") else sym


def gcc():
    pr = [a for a in args if a.startswith("-print-")]
    if "-print-file-name=include" in pr:
        print(os.path.join(os.path.dirname(os.path.realpath(sys.argv[0])), "include"))
        return
    if pr:
        run([P + "gcc"] + pr[:1])
        return
    out = []
    skip = 0
    for i, a in enumerate(args):
        if skip:
            skip -= 1
            continue
        if re.match(r"-(march|mcpu|mfloat-abi|mtune|mfpu)=", a) or a in (
                "-mapcs-frame", "-mno-thumb-interwork", "-ffunction-sections", "-fdata-sections", "-marm", "-mthumb", "-mlittle-endian",
                "-mthumb-interwork", "-mno-apcs-frame"):
            continue
        if a == "-isystem" and i + 1 < len(args) and "arm-none-eabi" in args[i + 1]:
            skip = 1
            continue
        out.append(a)
    if any(a.endswith("/asm.c") for a in out):
        # asm.c (asm2c) nomeia simbolos com __asm__("nome"): rotulos sem o '_' do i686 PE
        out.append('-D__asm__(x)=__asm__("_" x)')
    inc = subprocess.run([P + "gcc", "-print-file-name=include"], capture_output=True, text=True).stdout.strip()
    extra = ["-msse2", "-mfpmath=sse", "-malign-double", "-funsigned-char", "-fno-asynchronous-unwind-tables",
             "-fno-unwind-tables", "-D__ZX86__=1", "-isystem", os.path.join(os.path.dirname(os.path.realpath(sys.argv[0])), "include"), "-Wno-attributes"]
    run([P + "gcc"] + out + extra)


def nm():
    p = run([P + "nm"] + args, capture=True)
    for line in p.stdout.splitlines():
        parts = line.rstrip("\n").split(" ")
        if len(parts) >= 2 and parts[-1].startswith("_") and not line.endswith(":"):
            parts[-1] = parts[-1][1:]
            line = " ".join(parts)
        print(line)
    sys.stderr.write(p.stderr)
    sys.exit(p.returncode)


def tx_symfile(path, pairs):
    tmp = path + ".x86"
    with open(path) as f, open(tmp, "w") as g:
        for ln in f:
            ln = ln.rstrip("\n")
            if not ln.strip():
                continue
            if pairs:
                a, b = ln.split()[:2]
                g.write(f"{us(a)} {us(b)}\n")
            else:
                g.write(us(ln.strip()) + "\n")
    return tmp


def objcopy():
    out = []
    pending = None
    for a in args:
        if pending:  # forma "--opcao VALOR" (valor separado)
            if pending == "--redefine-sym":
                x, y = a.split("=", 1)
                out.append(f"{us(x)}={us(y)}")
            else:
                out.append(us(a))
            pending = None
            continue
        if a in ("--redefine-sym", "--weaken-symbol", "--localize-symbol", "--globalize-symbol",
                 "--keep-global-symbol", "--strip-symbol", "--keep-symbol"):
            out.append(a)
            pending = a
            continue
        m = re.match(r"(--(?:weaken-symbol|localize-symbol|globalize-symbol|keep-global-symbol|strip-symbol|keep-symbol))=(.*)$", a)
        if m:
            out.append(f"{m.group(1)}={us(m.group(2))}")
            continue
        m = re.match(r"--redefine-sym=(.*?)=(.*)$", a)
        if m:
            out.append(f"--redefine-sym={us(m.group(1))}={us(m.group(2))}")
            continue
        m = re.match(r"--keep-global-symbols=(.*)$", a)
        if m:
            out.append("--keep-global-symbols=" + tx_symfile(m.group(1), False))
            continue
        m = re.match(r"--redefine-syms=(.*)$", a)
        if m:
            out.append("--redefine-syms=" + tx_symfile(m.group(1), True))
            continue
        out.append(a)
    run([P + "objcopy"] + out)


def ld():
    out = []
    marks = None
    i = 0
    while i < len(args):
        a = args[i]
        m = re.match(r"--defsym=(.*?)=(.*)$", a)
        if m:
            v = m.group(2)
            out.append(f"--defsym={us(m.group(1))}={v if v.isdigit() or v.startswith('0x') else us(v)}")
        elif a == "-T":
            txt = open(args[i + 1]).read()
            m2 = re.search(r"\b([A-Za-z0-9_]+)_data_start\b", txt)
            if m2:
                marks = m2.group(1)  # script de programa: PE nao aguenta ld -r com script, so marcas
            else:
                out += ["-T", args[i + 1]]
            i += 1
        else:
            out.append(a)
        i += 1
    if marks is None:
        run([P + "ld"] + out)
    outf = out[out.index("-o") + 1]
    rc = subprocess.call([P + "ld"] + out)
    if rc:
        sys.exit(rc)
    hdr = subprocess.run([P + "objdump", "-h", outf], capture_output=True, text=True).stdout
    sz = {}
    for line in hdr.splitlines():
        f = line.split()
        if len(f) >= 3 and f[0].isdigit() and f[1] in (".data", ".bss"):
            sz[f[1]] = int(f[2], 16)
    add = []
    for sec, nm_ in ((".data", "data"), (".bss", "bss")):
        if sec in sz:
            add += [f"--add-symbol=_{marks}_{nm_}_start={sec}:0,global", f"--add-symbol=_{marks}_{nm_}_end={sec}:{sz[sec]:#x},global"]
        else:
            add += [f"--add-symbol=_{marks}_{nm_}_start=0,global", f"--add-symbol=_{marks}_{nm_}_end=0,global"]
    sys.exit(subprocess.call([P + "objcopy"] + add + [outf]))


{"gcc": gcc, "g++": gcc, "nm": nm, "objcopy": objcopy, "ld": ld,
 "readelf": lambda: run([P + "readelf"] + args)}.get(tool, lambda: sys.exit("xwrap: ferramenta desconhecida " + tool))()
