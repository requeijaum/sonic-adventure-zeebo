#!/usr/bin/env python3
"""Testes de host das ferramentas de pacote: gravacao atomica, zpak_strip e build_manifest.

  python3 ports/zeebo/tests/test_zpak_tools.py

Sem disco, sem SDK e sem zeebx. As partes que importam numpy/PIL (zpak_strip) sao puladas, com aviso,
numa maquina que nao os tem; o resto roda sempre.
"""
from __future__ import annotations

import os
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.join(HERE, '..', 'tools')
sys.path.insert(0, TOOLS)

fails = 0
skips = []


def check(cond: bool, msg: str) -> None:
    global fails
    if not cond:
        print('FALHA:', msg)
        fails += 1


def inode(p: str) -> int:
    return os.stat(p).st_ino


def zpak_names(path: str) -> list[str]:
    b = open(path, 'rb').read()
    magic, cnt = struct.unpack_from('<II', b, 0)
    return [b[8 + i * 40:8 + i * 40 + 32].split(b'\0')[0].decode() for i in range(cnt)]


def test_atomic_zpak(td: str) -> None:
    from extract_en_assets import write_zpak
    a = os.path.join(td, 'a.pak')
    write_zpak(a, [('one.prs', b'1' * 100), ('two.prs', b'2' * 50)])
    b = os.path.join(td, 'linked.pak')
    os.link(a, b)  # como o release.sh: a instalacao e um hard link do build
    before = open(b, 'rb').read()
    ino = inode(a)
    write_zpak(a, [('one.prs', b'X' * 100)])
    check(open(b, 'rb').read() == before, 'o hard link foi alterado por write_zpak (deveria manter o conteudo antigo)')
    check(inode(a) != ino, 'write_zpak escreveu no mesmo inode')
    check(zpak_names(a) == ['one.prs'], 'conteudo novo errado: %s' % zpak_names(a))
    check(not os.path.exists(a + '.tmp'), 'sobrou .tmp depois de write_zpak')


def test_atomic_zloc(td: str) -> None:
    try:
        import gen_ptbr
    except Exception as e:  # noqa: BLE001
        skips.append('gen_ptbr (%s)' % type(e).__name__)
        return
    a = os.path.join(td, 'x.ztx')
    gen_ptbr.write_zloc(a, {1: b'ola'})
    b = os.path.join(td, 'linked.ztx')
    os.link(a, b)
    before = open(b, 'rb').read()
    ino = inode(a)
    gen_ptbr.write_zloc(a, {1: b'ola', 2: b'mundo'})
    check(open(b, 'rb').read() == before, 'o hard link do .ztx foi alterado')
    check(inode(a) != ino, 'write_zloc escreveu no mesmo inode')
    check(not os.path.exists(a + '.tmp'), 'sobrou .tmp depois de write_zloc')


def test_zpak_strip(td: str) -> None:
    try:
        import zpak_strip  # noqa: F401
        from extract_en_assets import write_zpak
    except ImportError as e:
        skips.append('zpak_strip (%s)' % e.name)
        return
    p = os.path.join(td, 's.pak')
    write_zpak(p, [('keep.prs', b'k' * 30), ('drop.prs', b'd' * 30), ('also.prs', b'a' * 30)])
    script = os.path.join(TOOLS, 'zpak_strip.py')

    def run(*args: str) -> int:
        return subprocess.run([sys.executable, script, *args], capture_output=True).returncode

    before = open(p, 'rb').read()
    check(run(p, 'drop.prs', '--dry-run') == 0 and open(p, 'rb').read() == before, '--dry-run alterou o pak')
    ino = inode(p)
    check(run(p, 'drop.prs') == 0, 'remover um container existente deveria sair com 0')
    check(zpak_names(p) == ['also.prs', 'keep.prs'], 'depois do strip: %s' % zpak_names(p))
    check(inode(p) != ino, 'zpak_strip nao trocou o inode')
    check(run(p, 'nao_existe.prs') == 1, 'remover container ausente deveria sair com 1')
    check(zpak_names(p) == ['also.prs', 'keep.prs'], 'um nome ausente alterou o pak')


def ovl(td: str, name: str, magic: bytes, stamp: int) -> None:
    hdr = {b'OVL3': 48, b'OVL4': 76}[magic]
    b = bytearray(hdr + 8)
    b[:4] = magic
    struct.pack_into('<I', b, hdr - 4, stamp)
    open(os.path.join(td, name), 'wb').write(bytes(b))


def test_manifest(td: str) -> None:
    import build_manifest as M
    d = os.path.join(td, 'bm')
    os.mkdir(d)
    mod = os.path.join(d, 'sa1g.mod')
    check(M.audio_state(mod) == 'ausente', 'sem .mod deveria ser ausente')
    open(mod, 'wb').write(b'xx sa1z: audio ligado xx')
    check(M.audio_state(mod) == 'ligado', 'string de audio ligado nao reconhecida')
    open(mod, 'wb').write(b'xx sa1z: audio DESLIGADO (ZAUDIO_OFF; AUDIO=1 liga) xx')
    check(M.audio_state(mod) == 'DESLIGADO', 'string DESLIGADO nao reconhecida')
    open(mod, 'wb').write(b'nada')
    check(M.audio_state(mod) == 'indeterminado', 'sem string deveria ser indeterminado')
    open(mod, 'wb').write(b'sa1z: audio ligado sa1z: audio DESLIGADO')
    check(M.audio_state(mod) == 'indeterminado', 'as duas strings juntas deveriam ser indeterminado')

    ovl(d, 'a.ovl', b'OVL3', 0x11111111)
    ovl(d, 'b.ovl', b'OVL4', 0x11111111)
    n, st = M.ovl_stamps(d)
    check(n == 2 and st == {0x11111111: 2}, 'carimbos iguais: %s' % ((n, st),))
    ovl(d, 'c.ovl', b'OVL4', 0x22222222)
    n, st = M.ovl_stamps(d)
    check(n == 3 and len(st) == 2, 'carimbos misturados nao detectados: %s' % ((n, st),))
    open(os.path.join(d, 'lixo.ovl'), 'wb').write(b'XXXX' + bytes(80))
    n2, _ = M.ovl_stamps(d)
    check(n2 == 3, 'um .ovl com magia invalida entrou na conta')

    script = os.path.join(TOOLS, 'build_manifest.py')
    open(mod, 'wb').write(b'sa1z: audio DESLIGADO')
    rc = subprocess.run([sys.executable, script, '--check-audio', '--out-dir', d], capture_output=True).returncode
    check(rc == 1, '--check-audio com audio DESLIGADO deveria sair com 1 (saiu %d)' % rc)
    open(mod, 'wb').write(b'sa1z: audio ligado')
    rc = subprocess.run([sys.executable, script, '--check-audio', '--out-dir', d], capture_output=True).returncode
    check(rc == 0, '--check-audio com audio ligado deveria sair com 0 (saiu %d)' % rc)


def test_ram_summary(td: str) -> None:
    import ram_summary as R
    text = ('  sa1z: ram livre=33554432 total=0 maior bloco=0\n'
            '  sa1z: mem livre KB 0x00001f40\n  sa1z: mem livre KB 0x00001e00\n'
            '  sa1z: mem minimo livre KB 0x00001e00\n  sa1z: mem maior bloco KB 0x00000800\n'
            '  sa1z: mem livre KB 0xffffffff\n')  # negativo: ignorado
    r = R.parse(text)
    check(r['boots'] == [(33554432, 0, 0)], 'linha de boot: %s' % (r['boots'],))
    check(r['mem']['livre KB'] == [0x1f40, 0x1e00], 'amostras livre KB: %s' % (r['mem']['livre KB'],))
    lines, low = R.summarize(r)
    check(low == 7680, 'minimo observado deveria ser 7680 KB (0x1e00), veio %s' % (low,))
    check(any('nao informado' in l for l in lines), 'total 0 deveria sair como "nao informado"')
    script = os.path.join(TOOLS, 'ram_summary.py')
    log = os.path.join(td, 'r.log')
    open(log, 'w').write(text)
    rc = lambda *a: subprocess.run([sys.executable, script, log, *a], capture_output=True).returncode  # noqa: E731
    check(rc() == 0, 'resumo simples deveria sair com 0')
    check(rc('--min-free-kb', '8000') == 1, 'minimo abaixo do limite deveria sair com 1')
    check(rc('--min-free-kb', '1000') == 0, 'minimo acima do limite deveria sair com 0')
    open(log, 'w').write('nada de RAM aqui\n')
    check(rc() == 2, 'log sem linhas de RAM deveria sair com 2')
    r2 = R.parse('sa1z: main pilha do jogo (bytes) 0x00001800\nsa1z: main pilha do jogo (bytes) 0x00006400\n')
    check(r2['stack'] == [0x1800, 0x6400], 'pilha do jogo: %s' % (r2['stack'],))
    check(any('25600' in l for l in R.summarize(r2)[0]), 'resumo da pilha sem o pico')
    open(log, 'w').write('sa1z: main pilha do jogo (bytes) 0x0001a000\n')  # 106496 B = 81%
    check(rc('--max-stack-pct', '75') == 1, 'pilha de 81 por cento com limite 75 deveria sair com 1')
    check(rc('--max-stack-pct', '90') == 0, 'pilha de 81 por cento com limite 90 deveria sair com 0')


def test_doc_state(td: str) -> None:
    import doc_state_check as D
    sha = 'ab' * 32
    man = ('audio no modulo: ligado\nsa1g.mod: %s 123 B\noverlays: 2, carimbos: 0x11111111 x2\n' % sha)
    m = D.parse_manifest(man)
    check(m == {'sha': sha, 'stamp': '0x11111111', 'audio': 'ligado'}, 'manifesto lido: %s' % (m,))
    ok = '- **Build atual:** `sa1g.mod` `abababab…`, audio ligado, carimbo `0x11111111`.\n'
    check(D.check_doc('d', ok, m) == [], 'doc em dia reprovado: %s' % D.check_doc('d', ok, m))
    bad = '- **Build atual:** `sa1g.mod` `deadbeef…`, **DESLIGADO**, carimbo `0x22222222`.\n'
    check(len(D.check_doc('d', bad, m)) == 3, 'doc velho deveria dar 3 problemas: %s' % D.check_doc('d', bad, m))
    check(len(D.check_doc('d', 'nada aqui\n', m)) == 1, 'doc sem "Build atual" deveria reprovar')
    mixed = D.parse_manifest(man + 'MISTURADOS\n')
    check('stamp' not in mixed, 'carimbos misturados nao deveriam virar um carimbo unico')
    man_path = os.path.join(td, 'man')
    doc_path = os.path.join(td, 'doc.md')
    open(man_path, 'w').write(man)
    open(doc_path, 'w').write(ok)
    script = os.path.join(TOOLS, 'doc_state_check.py')
    run = lambda *a: subprocess.run([sys.executable, script, '--manifest', man_path, *a], capture_output=True).returncode  # noqa: E731
    check(run(doc_path) == 0, 'CLI com doc em dia deveria sair com 0')
    open(doc_path, 'w').write(bad)
    check(run(doc_path) == 1, 'CLI com doc velho deveria sair com 1')
    check(subprocess.run([sys.executable, script, '--manifest', os.path.join(td, 'nao'), doc_path],
                         capture_output=True).returncode == 2, 'sem manifesto deveria sair com 2')


def main() -> int:
    with tempfile.TemporaryDirectory(prefix='zpaktools_') as td:
        for t in (test_atomic_zpak, test_atomic_zloc, test_zpak_strip, test_manifest, test_ram_summary, test_doc_state):
            sub = os.path.join(td, t.__name__)
            os.mkdir(sub)
            try:
                t(sub)
            except ImportError as e:
                skips.append('%s (%s)' % (t.__name__, e.name))
    for s in skips:
        print('aviso: pulado:', s)
    print('zpak_tools: ok' if not fails else '%d falhas' % fails)
    return 1 if fails else 0


if __name__ == '__main__':
    raise SystemExit(main())
