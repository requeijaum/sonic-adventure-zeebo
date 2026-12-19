#!/usr/bin/env python3
"""
gera o .mif de SA1HELLO — o manifesto que diz ao console qual applet existe.

POR QUE ISSO EXISTE
-------------------
Um .mod sozinho nao e um jogo: e so codigo. O console precisa do .mif ao lado
para saber que classe de applet instanciar. Sem ele o modulo carrega, mas o
emulador responde "nenhum .mif encontrado ao lado do modulo" e o applet nunca
e criado.

O FORMATO (formato do Zeebo Backup v0.12, testado no console real)
------------------------------------------------------------------
O MIF minimo de 80 B e o MIF de 264 B gerado pelo template zsdk/cifc nao
apareceram no Appmgr do console fisico (o Memory Copy copiou, mas o applet nao
foi listado). O Zeebo Backup do Alan (alanzice/zeebo-backup v0.12, MIT) usa
outro layout de MIF, montado a mao em `app/brew/empacotar.py`, que foi
instalado pelo Memory Copy e aparece no menu de aplicativos do Zeebo. Este
gerador emite exatamente esse layout:

    cabecalho de 32 B:
      0x00  magic 0x0011, versao 1, flags 1, quantidade de registros
      0x08  offset da tabela de indice = 32
      0x0c  tamanho da tabela de indice (8 B por registro)
      0x10  offset da tabela de offsets de secoes = 32 + len(indice)
      0x14  quantidade de secoes (= quantidade de registros aqui)
      0x18  offset da primeira secao
      0x1c  tamanho total das secoes
    tabela de indice: 8 B por registro, `<HHI` = (tipo, id, i << 16)
    tabela de offsets: N+1 offsets u32, o ultimo e o fim do arquivo

    registro                  tipo     id   conteudo
    icone 64x64               0x0006   21   BMP 24 bits embrulhado em "\\x0c\\0image/bmp\\0"
    icone 16x16               0x0006   23   idem
    titulo                    0x0001   20   UTF-16LE com BOM ff fe ("Sonic Adventure")
    modulo                    0x5000   0    40 B: 0x1002, 0..., privilegios=0xFFFF,
                                             deps_count=1, ...
    applet                    0x5000   2    20 B: ClassID, 0, app_id=20, 0, flags=0
    dependencia               0x5000   3    8 B: 0x0101414E (AEECLSID_CARD0_ACCESS), 0

O titulo que o Appmgr mostra e o recurso (tipo 1, id 20), com os icones nos
ids 21/23 — os ids que o MIF do ZeeUtils usa. O modulo pede privilegio System
(0xFFFF), como o release do Zeebo Backup e o ZeeUtils; o applet usa app_id 20
e flags 0 (em vez de app_id 1000 e flags 0x20000001 do template cifc).

A dependencia 0x0101414E e obrigatoria para o applet enxergar o cartao SD
frontal (`fs:/card0/`); o firmware fecha os caminhos de drive sem ela. O
`pack_enand.py` continua validando a presenca dessa secao de 8 B.

Os nomes de arquivo do Memory Copy sao livres no diretorio `mif/` (o Zeebo
Backup usa `mif/zeeback.mif` + `mod/zeeback/zeeback.mod`); no layout do SA1
usamos `mif/<ClassID decimal>.mif` e `mod/<ClassID decimal>/`.

Ainda falta confirmar este MIF no console fisico com o jogo; o formato veio
do MIF que o Zeebo Backup instala e lista com sucesso.
"""

import struct
import sys

CLSID = 0x0BE07002   # AEECLSID_SA1HELLO, em src/sa1hello.bid
APP_ID = 20          # mesmo app_id do MIF testado no hardware (Zeebo Backup/ZeeUtils)
CARD0_ACCESS = 0x0101414E  # AEECLSID_CARD0_ACCESS: habilita fs:/card0/
PRIVS = 0xFFFF       # privilegio System, como o release do Zeebo Backup e o ZeeUtils
APPLET_FLAGS = 0     # o template cifc usava 0x20000001; o applet testado usa 0

TITLE = "Sonic Adventure"
ICON_64_ID = 21
ICON_16_ID = 23
TITLE_ID = 20


def _enc(s: str) -> bytes:
    return b"\xff\xfe" + s.encode("utf-16-le")


def _icon(size: int) -> bytes:
    """Icone de 24 bits no formato BMP que o BREW/ZeeUtils embute no MIF."""
    rows = bytearray()
    for y in reversed(range(size)):
        for x in range(size):
            u, v = x * 16 // size, y * 16 // size
            # fundo azul com borda escura; circulo amarelo e miolo vermelho (SA1)
            color = (11, 21, 32) if u in (0, 15) or v in (0, 15) else (40, 90, 180)
            if (u - 8) ** 2 + (v - 8) ** 2 < 16:
                color = (245, 200, 40)
            if (u - 8) ** 2 + (v - 8) ** 2 < 4:
                color = (200, 50, 40)
            rows.extend(reversed(color))  # BMP usa BGR
        rows.extend(bytes((-size * 3) % 4))
    bitmap = (
        struct.pack("<2sIHHI", b"BM", 54 + len(rows), 0, 0, 54)
        + struct.pack("<IiiHH6I", 40, size, size, 1, 24, 0, len(rows), 0, 0, 0, 0)
        + rows
    )
    return b"\x0c\x00image/bmp\x00" + bitmap


def gera(clsid: int = CLSID, app_id: int = APP_ID) -> bytes:
    titulo = _enc(TITLE)
    modulo = struct.pack(
        "<6I4H2I", 0x1002, 0, 0, 0, 0, 0,
        PRIVS, 0, 1, 1, 0, 0,
    )
    applet = struct.pack("<IIIII", clsid, 0, app_id, 0, APPLET_FLAGS)
    dependencia = struct.pack("<II", CARD0_ACCESS, 0)
    registros = [
        (6, ICON_64_ID, _icon(64)),
        (6, ICON_16_ID, _icon(16)),
        (1, TITLE_ID, titulo),
        (0x5000, 0, modulo),
        (0x5000, 2, applet),
        (0x5000, 3, dependencia),
    ]
    indice = b"".join(
        struct.pack("<HHI", tipo, rid, i << 16)
        for i, (tipo, rid, _) in enumerate(registros)
    )
    tabela_off = 32 + len(indice)
    offsets = [tabela_off + 4 * (len(registros) + 1)]
    for _, _, payload in registros:
        offsets.append(offsets[-1] + len(payload))
    cabecalho = struct.pack(
        "<4H6I",
        0x0011, 1, 1, len(registros),
        32, len(indice), tabela_off,
        len(registros), offsets[0], offsets[-1] - offsets[0],
    )
    assert len(cabecalho) == 0x20
    return (
        cabecalho
        + indice
        + struct.pack(f"<{len(offsets)}I", *offsets)
        + b"".join(payload for _, _, payload in registros)
    )


def main() -> int:
    saida = sys.argv[1] if len(sys.argv) > 1 else "sa1hello.mif"
    # ClassID opcional: cada applet tem o seu (sa1hello 0x0BE07002,
    # sa1z 0x0BE07003). Sem argumento, mantem o historico.
    esperado = int(sys.argv[2], 0) if len(sys.argv) > 2 else CLSID
    dados = gera(clsid=esperado)
    with open(saida, "wb") as f:
        f.write(dados)

    # conferir o que o Zeebx e o console vao ver, antes de qualquer coisa rodar
    nsec, = struct.unpack_from("<I", dados, 0x14)
    tabela, = struct.unpack_from("<I", dados, 0x10)
    bounds = struct.unpack_from(f"<{nsec + 1}I", dados, tabela)
    secoes = [dados[bounds[i]:bounds[i + 1]] for i in range(nsec)]
    applet = next(
        (s for s in secoes if len(s) == 20
         and struct.unpack_from("<I", s, 4)[0] == 0
         and struct.unpack_from("<I", s, 12)[0] == 0),
        None,
    )
    dep = next(
        (s for s in secoes if len(s) == 8 and struct.unpack_from("<II", s, 0) == (CARD0_ACCESS, 0)),
        None,
    )
    modulo = next(
        (s for s in secoes if len(s) == 40 and s[:4] == b"\x02\x10\x00\x00"),
        None,
    )
    icons = [s for s in secoes if s.startswith(b"\x0c\x00image/bmp")]
    clsid_gerado, = struct.unpack_from("<I", applet, 0) if applet else (0,)
    modulo_valores = struct.unpack("<6I4H2I", modulo) if modulo else (0,) * 12
    privs_valor, deps_count = modulo_valores[6], modulo_valores[9]
    print(f"  MIF  {saida}  ({len(dados)} bytes)")
    print(f"       ClassID={clsid_gerado:#010x}  secoes={nsec}  registro@{bounds[0]:#x}")
    print(f"       titulo=\"{TITLE}\"  icones={len(icons)}")
    print(f"       dependencia={CARD0_ACCESS:#010x}  privs={privs_valor:#06x}  "
          f"deps_count={deps_count}  app_id={APP_ID}  flags={APPLET_FLAGS:#x}")

    if clsid_gerado != esperado:
        print("erro: o ClassID gerado nao bate com o .bid do applet", file=sys.stderr)
        return 1
    if dep is None or modulo is None or privs_valor != PRIVS or deps_count != 1:
        print("erro: as secoes de dependencia/modulo sairam erradas", file=sys.stderr)
        return 1
    if len(icons) != 2:
        print("erro: os dois icones nao foram gerados", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
