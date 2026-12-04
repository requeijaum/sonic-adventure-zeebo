#!/usr/bin/env python3
"""Extrai opcionalmente os assets ocidentais do disco local USA Rev A (T22, sem bytes de ROM no git):

  1. event_adx_en.zva  - 2.088 slots alinhados 1:1 ao EVENT_ADX.AFS japones (via pareamento MD5 +
                         interpolacao monotona entre EVENT_ADX.AFS JP 2088 e EVENT_ADX.AFS USA 2044),
                         codificados em IMA ADPCM mono 16 kHz para o DSP do Zeebo (~38 MiB).
  2. sa1_sfx_en.pak    - 17 bancos *_E.MLT de vozes de gameplay/Chao renderizados via sfx_render
                         em ZSF1 IMA ADPCM 14 kHz sob o nome base (<stem>.zsf, ~3 MiB).
  3. sa1_tex_en.pak    - 33 arquivos *_E.PRS de menus/HUD/tutoriais/placares normalizados para a
                         contagem e nomes exatos do PVM japones correspondente (<stem>.prs, ~2.1 MiB).

Em runtime (zfile.c / zaudio.c), os tres arquivos so sao consultados quando `voice=en` no zmenu
(`zstrip_voice_mode() == 1`), preservando 100% do comportamento padrao JP (`voice=jp`) e fallback
por slot para `event_adx.zva` quando um clipe nao existe no disco USA.

Uso:
  python3 ports/zeebo/tools/extract_en_assets.py [--out-dir build/zeebo] [--jobs N]
"""
from __future__ import annotations

import argparse
import concurrent.futures as cf
import hashlib
import os
import shutil
import struct
import subprocess
import sys
import tempfile

ALIGN = 2048
ZPAK_MAGIC = 0x4B41505A  # 'ZPAK' LE
# Containers (nome JP, minusculo) que ficam fora de sa1_tex_en.pak E de sa1_tex_ptbr.pak. O layout do
# logo EN nao casa com o codigo JP que o port roda: com textures=en o titulo saiu com um retangulo cinza
# no lugar do logo e sem "Press Start" nem copyright (zeebx, quadros 361-430, comparado com
# textures=jp). build_tex_ptbr_pak.py e verify_tex_ptbr_pak.py importam esta mesma tabela.
TEX_EXCLUDE = {"ava_gtitle0.prs": "titulo corrompido com o codigo JP (visto no zeebx em 04/12/2026)"}
ZVA_MAGIC = b"ZVA1"


def default_usa_track3() -> str:
    env_p = os.environ.get("SA1_USA_TRACK3", "")
    if env_p and os.path.isfile(env_p):
        return env_p
    cand = os.path.expanduser(
        "~/projects/sa1-zeebo/disc/Sonic Adventure (USA) (En,Ja,Fr,De,Es) (Rev A)/"
        "Sonic Adventure (USA) (En,Ja,Fr,De,Es) (Rev A) (Track 3).bin"
    )
    return cand if os.path.isfile(cand) else ""


def read_sec(fh, lba: int) -> bytes:
    fh.seek((lba - 45000) * 2352 + 16)
    return fh.read(2048)


def read_iso_at(fh, lba: int, off_bytes: int, ln: int) -> bytes:
    out = bytearray()
    cur_lba = lba + (off_bytes // 2048)
    sec_off = off_bytes % 2048
    rem = ln
    while rem > 0:
        fh.seek((cur_lba - 45000) * 2352 + 16 + sec_off)
        take = min(2048 - sec_off, rem)
        ch = fh.read(take)
        if not ch:
            break
        out.extend(ch)
        rem -= len(ch)
        cur_lba += 1
        sec_off = 0
    return bytes(out)


def read_iso_file(fh, lba: int, sz: int) -> bytes:
    return read_iso_at(fh, lba, 0, sz)


def list_dir(fh, lba: int, sz: int) -> dict[str, tuple[int, int]]:
    entries: dict[str, tuple[int, int]] = {}
    for s in range((sz + 2047) // 2048):
        blk = read_sec(fh, lba + s)
        at = 0
        while at < len(blk) and blk[at] > 0:
            rec = blk[at : at + blk[at]]
            elba = struct.unpack_from("<I", rec, 2)[0]
            esz = struct.unpack_from("<I", rec, 10)[0]
            nlen = rec[32]
            nm = rec[33 : 33 + nlen].decode("ascii", "ignore").split(";")[0]
            entries[nm] = (elba, esz)
            at += blk[at]
    return entries


def fix_wav_riff(wav: bytes) -> bytes:
    if len(wav) < 44 or wav[:4] != b"RIFF" or wav[8:12] != b"WAVE":
        return wav
    ba = bytearray(wav)
    struct.pack_into("<I", ba, 4, len(ba) - 8)
    at = 12
    while at + 8 <= len(ba):
        cid = bytes(ba[at : at + 4])
        csz = struct.unpack_from("<I", ba, at + 4)[0]
        if cid == b"data":
            struct.pack_into("<I", ba, at + 4, len(ba) - (at + 8))
            break
        if csz == 0xFFFFFFFF or at + 8 + csz > len(ba):
            break
        at += 8 + csz + (csz & 1)
    return bytes(ba)


def write_zpak(dst_pak: str, items: list[tuple[str, bytes]]) -> tuple[int, int]:
    normed = sorted(items, key=lambda kv: kv[0].lower())
    cnt = len(normed)
    hdr_len = 8 + cnt * 40
    cur_off = (hdr_len + ALIGN - 1) & ~(ALIGN - 1)
    idx_buf = bytearray(hdr_len)
    struct.pack_into("<II", idx_buf, 0, ZPAK_MAGIC, cnt)
    spans = []
    for i, (name, blob) in enumerate(normed):
        low = name.lower().encode("ascii")
        assert len(low) < 32
        base = 8 + i * 40
        idx_buf[base : base + len(low)] = low
        struct.pack_into("<II", idx_buf, base + 32, cur_off, len(blob))
        spans.append((cur_off, blob))
        cur_off = (cur_off + len(blob) + ALIGN - 1) & ~(ALIGN - 1)

    # Grava em arquivo temporario e troca por os.replace: o destino ganha inode novo. Um release.sh
    # anterior pode ter feito hard link de build/zeebo para a arvore instalada; escrever no lugar
    # alteraria a instalacao sem avisar.
    tmp_pak = dst_pak + ".tmp"
    with open(tmp_pak, "wb") as fh:
        fh.write(idx_buf)
        if spans and spans[0][0] > len(idx_buf):
            fh.write(b"\x00" * (spans[0][0] - len(idx_buf)))
        for i, (off, blob) in enumerate(spans):
            fh.write(blob)
            end_pos = off + len(blob)
            next_off = spans[i + 1][0] if i + 1 < len(spans) else end_pos
            if next_off > end_pos:
                fh.write(b"\x00" * (next_off - end_pos))
    os.replace(tmp_pak, dst_pak)
    return cnt, os.path.getsize(dst_pak)


def parse_pvm(blob: bytes):
    if len(blob) < 12 or blob[:4] != b"PVMH":
        return None
    hsz = struct.unpack_from("<I", blob, 4)[0]
    flags, cnt = struct.unpack_from("<HH", blob, 8)
    stride = (
        2
        + (28 if (flags & 8) else 0)
        + (4 if (flags & 4) else 0)
        + (4 if (flags & 2) else 0)
        + (4 if (flags & 1) else 0)
    )
    hdr_ents = [bytearray(blob[12 + i * stride : 12 + (i + 1) * stride]) for i in range(cnt)]
    pvrs = []
    at = 8 + hsz
    while len(pvrs) < cnt and at < len(blob):
        idx = blob.find(b"PVRT", at)
        if idx < 0:
            return None
        csz = struct.unpack_from("<I", blob, idx + 4)[0]
        pvrs.append(blob[idx : idx + 8 + csz])
        at = idx + 8 + csz
    return flags, hdr_ents, pvrs


def build_pvm(flags: int, hdr_ents: list[bytearray], pvrs: list[bytes]) -> bytes:
    body = bytearray(struct.pack("<HH", flags, len(hdr_ents)))
    for i, he in enumerate(hdr_ents):
        hc = bytearray(he)
        struct.pack_into("<H", hc, 0, i)
        body += hc
    while (8 + len(body)) & 15:
        body += b"\x00"
    out = bytearray(b"PVMH") + struct.pack("<I", len(body)) + body
    for pvr in pvrs:
        while len(out) & 15:
            out += b"\x00"
        out += pvr
    return bytes(out)


def build_tex_en_pak(repo: str, out_dir: str, prscomp: str, fh, sa_dir: dict[str, tuple[int, int]],
                     jp_dir: str = "") -> None:
    jp_dir = jp_dir or out_dir  # onde ficam os .prs/.pvr JP de origem (pode diferir do destino)
    dst_pak = os.path.join(out_dir, "sa1_tex_en.pak")
    if os.path.isfile(dst_pak) and os.path.getsize(dst_pak) > 100_000:
        print(f"[T22/TEX] sa1_tex_en.pak ja pronto ({os.path.getsize(dst_pak)} B)")
        return

    items: list[tuple[str, bytes]] = []
    with tempfile.TemporaryDirectory(prefix="sa1texen_") as td:
        for k in sorted(x for x in sa_dir if x.endswith("_E.PRS")):
            stem_jp = (k[:-6] + ".prs").lower()
            if stem_jp in TEX_EXCLUDE:
                print(f"[T22/TEX] {k} fora do pak: {TEX_EXCLUDE[stem_jp]}")
                continue
            jp_p = os.path.join(jp_dir, stem_jp)
            if not os.path.isfile(jp_p):
                continue
            us_raw = read_iso_file(fh, *sa_dir[k])
            us_prs_p = os.path.join(td, "us.prs")
            us_pvm_p = os.path.join(td, "us.pvm")
            jp_pvm_p = os.path.join(td, "jp.pvm")
            out_pvm_p = os.path.join(td, "out.pvm")
            out_prs_p = os.path.join(td, "out.prs")
            open(us_prs_p, "wb").write(us_raw)
            subprocess.run([prscomp, "d", us_prs_p, us_pvm_p], check=True)
            subprocess.run([prscomp, "d", jp_p, jp_pvm_p], check=True)
            jp_parsed = parse_pvm(open(jp_pvm_p, "rb").read())
            us_parsed = parse_pvm(open(us_pvm_p, "rb").read())
            if not jp_parsed or not us_parsed:
                continue
            jf, jh, _jp = jp_parsed
            uf, uh, up = us_parsed
            if len(uh) < len(jh):
                continue
            merged_h = []
            merged_p = []
            for i in range(len(jh)):
                # Em TUTOMSG_KNUCKLES_E.PRS o disco US pos tprf_06_e no slot 0 (onde o JP espera o icone n_emerald 256x64)
                # e prf_null0..7 nos slots 19..23, 26: preserva a fatia JP nesses slots para nao quebrar o radar/dicas.
                us_nm = uh[i][2:30].split(b"\x00", 1)[0].decode("ascii", "ignore").lower() if (uf & 8) else ""
                jp_nm = jh[i][2:30].split(b"\x00", 1)[0].decode("ascii", "ignore").lower() if (jf & 8) else ""
                use_jp = (jp_nm == "n_emerald" and us_nm != "n_emerald") or us_nm.startswith("prf_null")
                src_h = jh[i] if (use_jp and len(jh[i]) == len(uh[i])) else uh[i]
                he = bytearray(src_h)
                if (uf & 8) and (jf & 8):
                    he[2:30] = jh[i][2:30]
                # GBIX: o jogo acha texturas compartilhadas (botoes do pause) pelo indice global do JP
                if (uf & 1) and (jf & 1) and uf == jf and len(he) == len(jh[i]):
                    he[-4:] = jh[i][-4:]
                merged_h.append(he)
                merged_p.append(_jp[i] if use_jp else up[i])
            rebuilt = build_pvm(uf, merged_h, merged_p)
            open(out_pvm_p, "wb").write(rebuilt)
            subprocess.run([prscomp, "c", out_pvm_p, out_prs_p], check=True, stdout=subprocess.DEVNULL)
            items.append((stem_jp, open(out_prs_p, "rb").read()))

    cnt, sz = write_zpak(dst_pak, items)
    print(f"[T22/TEX] sa1_tex_en.pak gerado: {cnt} PVMs ocidentais ({sz / 1048576:.2f} MiB)")


def _resample_wav_14k(wav: bytes) -> bytes:
    if len(wav) < 44 or wav[:4] != b"RIFF":
        return wav
    rate = struct.unpack_from("<I", wav, 24)[0]
    if rate <= 14000:
        return fix_wav_riff(wav)
    p = subprocess.run(
        [
            "ffmpeg", "-v", "error", "-f", "wav", "-i", "pipe:0",
            "-ar", "14000", "-ac", "1", "-c:a", "adpcm_ima_wav", "-f", "wav", "pipe:1",
        ],
        input=wav,
        capture_output=True,
        check=True,
    )
    return fix_wav_riff(p.stdout)


def build_sfx_en_pak(repo: str, out_dir: str, jobs: int, fh, sa_dir: dict[str, tuple[int, int]]) -> None:
    dst_pak = os.path.join(out_dir, "sa1_sfx_en.pak")
    if os.path.isfile(dst_pak) and os.path.getsize(dst_pak) > 100_000:
        print(f"[T22/SFX] sa1_sfx_en.pak ja pronto ({os.path.getsize(dst_pak)} B)")
        return

    with tempfile.TemporaryDirectory(prefix="sa1sfxen_") as td:
        sfx_bin = os.path.join(td, "sfx_render")
        subprocess.run(
            [
                "g++", "-O2", "-std=c++17",
                os.path.join(repo, "ports/zeebo/tools/sfx_render.cpp"),
                os.path.join(repo, "engine/pc/sound.cpp"),
                os.path.join(repo, "engine/pc/dsp.cpp"),
                f"-I{os.path.join(repo, 'engine/pc')}",
                f"-I{os.path.join(repo, 'engine/include')}",
                f"-I{os.path.join(repo, 'engine')}",
                "-lm", "-o", sfx_bin,
            ],
            check=True,
        )
        disc_td = os.path.join(td, "disc")
        zsf_td = os.path.join(td, "zsf")
        os.makedirs(disc_td, exist_ok=True)
        os.makedirs(zsf_td, exist_ok=True)
        mlt_names = []
        for k in sorted(x for x in sa_dir if x.endswith("_E.MLT")):
            base_mlt = (k[:-6] + ".mlt").lower()
            open(os.path.join(disc_td, base_mlt), "wb").write(read_iso_file(fh, *sa_dir[k]))
            mlt_names.append(base_mlt)

        subprocess.run([sfx_bin, disc_td, zsf_td, *mlt_names], check=True)

        # Reamostra cada ZSF1 para 14 kHz IMA ADPCM (mesma taxa do eNAND JP, mas autocontido em ZSF1)
        items: list[tuple[str, bytes]] = []
        for fn in sorted(os.listdir(zsf_td)):
            if not fn.endswith(".zsf"):
                continue
            raw = open(os.path.join(zsf_td, fn), "rb").read()
            assert raw[:4] == b"ZSF1"
            n = struct.unpack_from("<I", raw, 4)[0]
            ents = [bytearray(raw[8 + i * 16 : 8 + (i + 1) * 16]) for i in range(n)]
            wavs = [raw[struct.unpack_from("<I", e, 8)[0] : sum(struct.unpack_from("<II", e, 8))] for e in ents]
            with cf.ThreadPoolExecutor(max_workers=jobs) as ex:
                wavs_14k = list(ex.map(_resample_wav_14k, wavs))
            hdr = bytearray(8 + n * 16)
            hdr[0:4] = b"ZSF1"
            struct.pack_into("<I", hdr, 4, n)
            pool = bytearray()
            base_off = 8 + n * 16
            for i, (e, w) in enumerate(zip(ents, wavs_14k)):
                if len(w) >= 28 and w[:4] == b"RIFF":
                    struct.pack_into("<I", e, 4, struct.unpack_from("<I", w, 24)[0])
                struct.pack_into("<II", e, 8, base_off + len(pool), len(w))
                hdr[8 + i * 16 : 8 + (i + 1) * 16] = e
                pool.extend(w)
            items.append((fn.lower(), bytes(hdr + pool)))

    cnt, sz = write_zpak(dst_pak, items)
    print(f"[T22/SFX] sa1_sfx_en.pak gerado: {cnt} bancos ZSF1 14 kHz ({sz / 1048576:.2f} MiB)")


def _encode_adx_16k(job: tuple[int, bytes]) -> tuple[int, bytes]:
    ji, adx = job
    if len(adx) < 32 or adx[0] != 0x80:
        return ji, b""
    pcm = subprocess.run(
        ["ffmpeg", "-v", "error", "-f", "adx", "-i", "pipe:0", "-ar", "16000", "-ac", "1", "-f", "s16le", "pipe:1"],
        input=adx,
        capture_output=True,
    )
    if pcm.returncode != 0 or not pcm.stdout:
        return ji, b""
    wav = subprocess.run(
        [
            "ffmpeg", "-v", "error", "-f", "s16le", "-ar", "16000", "-ac", "1", "-i", "pipe:0",
            "-c:a", "adpcm_ima_wav", "-f", "wav", "pipe:1",
        ],
        input=pcm.stdout,
        capture_output=True,
    )
    if wav.returncode != 0 or not wav.stdout:
        return ji, b""
    return ji, fix_wav_riff(wav.stdout)


def build_event_adx_en_zva(out_dir: str, jobs: int, fh, sa_dir: dict[str, tuple[int, int]]) -> None:
    dst_zva = os.path.join(out_dir, "event_adx_en.zva")
    if os.path.isfile(dst_zva) and os.path.getsize(dst_zva) > 10_000_000:
        print(f"[T22/VOZ] event_adx_en.zva ja pronto ({os.path.getsize(dst_zva)} B)")
        return

    jp_afs_path = os.path.join(out_dir, "event_adx.afs")
    if not os.path.isfile(jp_afs_path):
        raise FileNotFoundError(f"Nao encontrado {jp_afs_path} para alinhar os 2088 flids JP -> USA!")

    us_jp_lba, _ = sa_dir["EVENT_ADX.AFS"]
    us_en_lba, _ = sa_dir["EVENT_ADX_US.AFS"]

    with open(jp_afs_path, "rb") as jf:
        j_cnt = struct.unpack("<I", jf.read(8)[4:])[0]
        j_tab = [struct.unpack("<II", jf.read(8)) for _ in range(j_cnt)]

        u_hd = read_iso_at(fh, us_jp_lba, 0, 8 + 2048 * 8)
        u_cnt = struct.unpack_from("<I", u_hd, 4)[0]
        u_tab = [struct.unpack_from("<II", u_hd, 8 + i * 8) for i in range(u_cnt)]

        ue_hd = read_iso_at(fh, us_en_lba, 0, 8 + u_cnt * 8)
        ue_tab = [struct.unpack_from("<II", ue_hd, 8 + i * 8) for i in range(u_cnt)]

        u_map: dict[tuple[int, bytes], list[int]] = {}
        for ui, (uoff, usz) in enumerate(u_tab):
            if usz > 0:
                sig = (usz, hashlib.md5(read_iso_at(fh, us_jp_lba, uoff, min(usz, 1024))).digest())
                u_map.setdefault(sig, []).append(ui)

        j_sigs = []
        mapped: dict[int, int] = {}
        for ji, (joff, jsz) in enumerate(j_tab):
            if jsz == 0:
                j_sigs.append(None)
                continue
            jf.seek(joff)
            sig = (jsz, hashlib.md5(jf.read(min(jsz, 1024))).digest())
            j_sigs.append(sig)
            if sig in u_map and len(u_map[sig]) == 1:
                mapped[ji] = u_map[sig][0]

        # Desempata clipes curtos duplicados pela continuidade monotona com as ancoras vizinhas
        skeys = sorted(mapped)
        for ji, sig in enumerate(j_sigs):
            if ji in mapped or sig is None or sig not in u_map:
                continue
            cands = u_map[sig]
            # Acha a ancora unica mais proxima
            nearest = min(skeys, key=lambda k: abs(k - ji))
            expected_ui = mapped[nearest] + (ji - nearest)
            best_ui = min(cands, key=lambda u: abs(u - expected_ui))
            if abs(best_ui - expected_ui) <= 4:
                mapped[ji] = best_ui

        # Interpola lacunas 1:1 onde (b - a) == (mapped[b] - mapped[a])
        skeys = sorted(mapped)
        for a, b in zip(skeys, skeys[1:]):
            if b - a > 1 and mapped[b] - mapped[a] == b - a:
                for k in range(a + 1, b):
                    mapped[k] = mapped[a] + (k - a)

        print(f"[T22/VOZ] Alinhados {len(mapped)}/{j_cnt} flids JP -> EVENT_ADX_US.AFS ({u_cnt} faixas); codificando 16 kHz IMA ADPCM...", flush=True)
        adx_jobs: list[tuple[int, bytes]] = []
        for ji in range(j_cnt):
            ui = mapped.get(ji)
            if ui is not None and 0 <= ui < len(ue_tab):
                eoff, esz = ue_tab[ui]
                if esz > 32:
                    adx_jobs.append((ji, read_iso_at(fh, us_en_lba, eoff, esz)))

    encoded: dict[int, bytes] = {}
    with cf.ProcessPoolExecutor(max_workers=jobs) as ex:
        for ji, wbytes in ex.map(_encode_adx_16k, adx_jobs, chunksize=32):
            if wbytes:
                encoded[ji] = wbytes

    hdr = bytearray(8 + j_cnt * 8)
    hdr[0:4] = ZVA_MAGIC
    struct.pack_into("<I", hdr, 4, j_cnt)
    cur_off = len(hdr)
    with open(dst_zva, "wb") as out_f:
        for ji in range(j_cnt):
            w = encoded.get(ji, b"")
            if w:
                struct.pack_into("<II", hdr, 8 + ji * 8, cur_off, len(w))
                cur_off += len(w)
            else:
                struct.pack_into("<II", hdr, 8 + ji * 8, 0, 0)
        out_f.write(hdr)
        for ji in range(j_cnt):
            w = encoded.get(ji, b"")
            if w:
                out_f.write(w)

    print(f"[T22/VOZ] event_adx_en.zva gerado: {len(encoded)}/{j_cnt} falas EN ({os.path.getsize(dst_zva) / 1048576:.2f} MiB)")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--repo", default=os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "..")))
    ap.add_argument("--out-dir", default="")
    ap.add_argument("--track3", default="")
    ap.add_argument("--jobs", type=int, default=max(2, os.cpu_count() or 4))
    ap.add_argument("--jp-dir", default="", help="de onde ler os .prs/.pvr JP (padrao: --out-dir)")
    ap.add_argument("--only", action="append", choices=("tex", "sfx", "voice"),
                    help="gera so estes artefatos (repetivel); padrao: os tres")
    args = ap.parse_args()
    only = set(args.only or ("tex", "sfx", "voice"))

    repo = os.path.abspath(args.repo)
    out_dir = os.path.abspath(args.out_dir) if args.out_dir else os.path.join(repo, "build", "zeebo")
    track3 = args.track3 or default_usa_track3()
    if not track3 or not os.path.isfile(track3):
        print("extract_en_assets: disco USA Rev A ausente (defina SA1_USA_TRACK3); pulando.", file=sys.stderr)
        return 0

    prscomp = os.path.join(out_dir, "game", "prscomp")
    if not os.path.isfile(prscomp):
        os.makedirs(os.path.dirname(prscomp), exist_ok=True)  # --out-dir novo ainda nao tem game/
        subprocess.run(
            ["gcc", "-O2", os.path.join(repo, "ports/zeebo/tools/prscomp.c"), os.path.join(repo, "ports/zeebo/assets/prs.c"),
             f"-I{os.path.join(repo, 'ports/zeebo/assets')}", "-o", prscomp],
            check=True,
        )

    with open(track3, "rb") as fh:
        pvd = read_sec(fh, 45016)
        assert pvd[1:6] == b"CD001"
        root = list_dir(fh, struct.unpack_from("<I", pvd, 158)[0], struct.unpack_from("<I", pvd, 166)[0])
        sa_dir = list_dir(fh, *root["SONICADV"])
        if "tex" in only:
            build_tex_en_pak(repo, out_dir, prscomp, fh, sa_dir, jp_dir=os.path.abspath(args.jp_dir) if args.jp_dir else "")
        if "sfx" in only:
            build_sfx_en_pak(repo, out_dir, args.jobs, fh, sa_dir)
        if "voice" in only:
            build_event_adx_en_zva(out_dir, args.jobs, fh, sa_dir)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
