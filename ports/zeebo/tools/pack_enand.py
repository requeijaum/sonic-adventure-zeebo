#!/usr/bin/env python3
"""Gera a distribuicao enxuta (Eixo O: O1..O5) para caber na eNAND real de 1 GB do Zeebo.

Uso:
  python3 ports/zeebo/tools/pack_enand.py <SRC_MOD_DIR> <DST_GAME_DIR> [--jobs N] [--bgm-max-pak-kb 512]

O1: Remove duplicatas mortas (.adx, event_adx.afs, .mlt e <prog>.prs SH-4 cobertos por .ovl ARM).
O2: Corta duplicacao intro+loop nos .mp3 a partir dos marcadores ADX e reencoda em 72k/80k joint-stereo.
O3: Reencoda os 10 FMVs .sfd em MPEG-1 PS 320x240 30fps 2-pass sem trilha ADX morta (-an).
O4: Deduplica globalmente as ondas dos 113 .zsf em sfx_waves.bin + ZSF2 (14 kHz IMA ADPCM) e
    reamostra event_adx.zva para 16 kHz IMA ADPCM (-27% disco e -27% pico de RAM de voz).
O5: Empacota assets frios em containers ZPAK v1 alinhados a 2048 B (sa1_ovl.pak, sa1_prs.pak,
    sa1_tex.pak, sa1_bin.pak, sa1_sfx.pak, sa1_bgm.pak, sa1_video.pak), deixando soltas apenas
    as faixas .mp3 maiores que --bgm-max-pak-kb para streaming ZMM_FILE_NAME com 0 B de RAM.
"""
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
PRIORITY_BGM = {"title", "title2", "mainthem", "sonic", "sa1_600", "sah448_6", "slh448_1", "sprsonic"}


def fix_wav_riff(wav: bytes) -> bytes:
    if len(wav) < 44 or wav[:4] != b"RIFF" or wav[8:12] != b"WAVE":
        return wav
    ba = bytearray(wav)
    struct.pack_into("<I", ba, 4, len(ba) - 8)
    at = 12
    while at + 8 <= len(ba):
        cid = bytes(ba[at:at + 4])
        csz = struct.unpack_from("<I", ba, at + 4)[0]
        if cid == b"data":
            struct.pack_into("<I", ba, at + 4, len(ba) - (at + 8))
            break
        if csz == 0xFFFFFFFF or at + 8 + csz > len(ba):
            break
        at += 8 + csz + (csz & 1)
    return bytes(ba)


def adx_info(path: str):
    with open(path, "rb") as fh:
        h = fh.read(0x30)
    if len(h) < 0x20 or h[0] != 0x80:
        return None
    rate, total = struct.unpack(">II", h[8:16])
    ls = le = 0
    if h[18] == 3 and len(h) >= 0x2C and struct.unpack(">I", h[0x18:0x1C])[0]:
        ls = struct.unpack(">I", h[0x1C:0x20])[0]
        le = struct.unpack(">I", h[0x24:0x28])[0]
    return rate, total, ls, le


def encode_mp3_one(job):
    src_adx, src_mp3, dst_mp3, start, end, kbps = job
    if os.path.exists(dst_mp3) and os.path.getsize(dst_mp3) > 128:
        return dst_mp3
    af = []
    inp = src_adx if (src_adx and os.path.exists(src_adx)) else src_mp3
    if src_adx and os.path.exists(src_adx) and (start is not None or end is not None):
        parts = []
        if start is not None:
            parts.append(f"start_sample={start}")
        if end is not None:
            parts.append(f"end_sample={end}")
        af = ["-af", "atrim=" + ":".join(parts) + ",asetpts=N/SR/TB"]
    cmd = [
        "ffmpeg", "-v", "error", "-y", "-i", inp, *af,
        "-c:a", "libmp3lame", "-b:a", f"{kbps}k", "-joint_stereo", "1",
        "-ar", "44100", "-ac", "2", dst_mp3,
    ]
    subprocess.run(cmd, check=True)
    return dst_mp3


def encode_sfd_one(job):
    src_sfd, dst_sfd, kbps = job
    if os.path.exists(dst_sfd) and os.path.getsize(dst_sfd) > 4096:
        return dst_sfd
    with tempfile.TemporaryDirectory(prefix="sa1sfd_") as td:
        logp = os.path.join(td, "p2")
        vf = "fps=30,scale=320:240:flags=lanczos"
        common = [
            "-vf", vf, "-r", "30", "-an", "-c:v", "mpeg1video",
            "-b:v", f"{kbps}k", "-maxrate", f"{int(kbps * 1.6)}k", "-bufsize", "320k",
        ]
        subprocess.run(
            ["ffmpeg", "-v", "error", "-y", "-i", src_sfd, *common,
             "-pass", "1", "-passlogfile", logp, "-f", "mpeg", "/dev/null"],
            check=True,
        )
        subprocess.run(
            ["ffmpeg", "-v", "error", "-y", "-i", src_sfd, *common,
             "-pass", "2", "-passlogfile", logp, "-f", "mpeg", dst_sfd],
            check=True,
        )
    return dst_sfd


def resample_ima_wav(job):
    idx, wav_bytes, target_hz = job
    if len(wav_bytes) < 44 or wav_bytes[:4] != b"RIFF":
        return idx, wav_bytes
    src_rate = struct.unpack_from("<I", wav_bytes, 24)[0]
    if src_rate <= target_hz:
        return idx, fix_wav_riff(wav_bytes)
    fixed_in = fix_wav_riff(wav_bytes)
    pcm = subprocess.run(
        ["ffmpeg", "-v", "error", "-f", "wav", "-i", "-",
         "-ar", str(target_hz), "-ac", "1", "-f", "s16le", "-"],
        input=fixed_in, capture_output=True,
    )
    if pcm.returncode != 0 or not pcm.stdout:
        return idx, fixed_in
    out = subprocess.run(
        ["ffmpeg", "-v", "error", "-f", "s16le", "-ar", str(target_hz), "-ac", "1",
         "-i", "-", "-c:a", "adpcm_ima_wav", "-f", "wav", "-"],
        input=pcm.stdout, capture_output=True,
    )
    if out.returncode != 0 or not out.stdout:
        return idx, fixed_in
    return idx, fix_wav_riff(out.stdout)


def write_zpak(dst_pak: str, items: list[tuple[str, bytes | str]]):
    """Escreve ZPAK v1 com entradas ordenadas lexicograficamente e payloads alinhados a 2048 B."""
    normed = []
    seen = set()
    for name, src in items:
        low = name.lower()
        if len(low.encode("ascii")) >= 32:
            raise ValueError(f"Nome muito longo para ZPAK (max 31): {low}")
        if low in seen:
            continue
        seen.add(low)
        normed.append((low, src))
    normed.sort(key=lambda x: x[0])

    cnt = len(normed)
    hdr_len = 8 + cnt * 40
    cur_off = (hdr_len + ALIGN - 1) & ~(ALIGN - 1)

    index_buf = bytearray(8 + cnt * 40)
    struct.pack_into("<II", index_buf, 0, ZPAK_MAGIC, cnt)

    spans = []
    for idx, (low, src) in enumerate(normed):
        sz = os.path.getsize(src) if isinstance(src, str) else len(src)
        nb = low.encode("ascii")
        base = 8 + idx * 40
        index_buf[base:base + len(nb)] = nb
        struct.pack_into("<II", index_buf, base + 32, cur_off, sz)
        spans.append((cur_off, sz, src))
        cur_off = (cur_off + sz + ALIGN - 1) & ~(ALIGN - 1)

    with open(dst_pak, "wb") as fh:
        fh.write(index_buf)
        if spans:
            pad0 = spans[0][0] - len(index_buf)
            if pad0 > 0:
                fh.write(b"\x00" * pad0)
        for idx, (off, sz, src) in enumerate(spans):
            if isinstance(src, str):
                with open(src, "rb") as sf:
                    shutil.copyfileobj(sf, fh, 1024 * 1024)
            else:
                fh.write(src)
            end_pos = off + sz
            next_off = spans[idx + 1][0] if idx + 1 < len(spans) else end_pos
            if next_off > end_pos:
                fh.write(b"\x00" * (next_off - end_pos))
    return cnt, os.path.getsize(dst_pak)


def build_sfx_zsf2(src_dir: str, work_dir: str, jobs: int, target_hz: int = 14000):
    waves_bin = os.path.join(work_dir, "sfx_waves.bin")
    zsf2_dir = os.path.join(work_dir, "zsf2")
    os.makedirs(zsf2_dir, exist_ok=True)

    zsf_files = sorted(fn for fn in os.listdir(src_dir) if fn.lower().endswith(".zsf"))
    if os.path.exists(waves_bin) and len(os.listdir(zsf2_dir)) == len(zsf_files):
        return waves_bin, [os.path.join(zsf2_dir, fn.lower()) for fn in zsf_files]

    unique_blobs = []
    sha_to_id = {}
    bank_entries = []  # (fn_low, [(e_prefix8, wave_id)])

    for fn in zsf_files:
        data = open(os.path.join(src_dir, fn), "rb").read()
        if len(data) < 8 or data[:4] != b"ZSF1":
            continue
        n = struct.unpack_from("<I", data, 4)[0]
        ents = []
        for i in range(n):
            ent = data[8 + i * 16: 8 + (i + 1) * 16]
            off, ln = struct.unpack_from("<II", ent, 8)
            wav = data[off: off + ln]
            h = hashlib.sha1(wav).digest()
            wid = sha_to_id.get(h)
            if wid is None:
                wid = len(unique_blobs)
                sha_to_id[h] = wid
                unique_blobs.append(wav)
            ents.append((bytearray(ent[:8]), wid))
        bank_entries.append((fn.lower(), ents))

    print(f"[O4/SFX] {len(zsf_files)} bancos -> {len(unique_blobs)} ondas unicas; reamostrando >{target_hz} Hz...", flush=True)
    resampled = [b""] * len(unique_blobs)
    with cf.ProcessPoolExecutor(max_workers=jobs) as ex:
        for wid, wbytes in ex.map(resample_ima_wav, [(i, b, target_hz) for i, b in enumerate(unique_blobs)], chunksize=32):
            resampled[wid] = wbytes

    wave_offs = []
    pool_pos = 0
    with open(waves_bin, "wb") as wf:
        for w in resampled:
            wave_offs.append((pool_pos, len(w)))
            wf.write(w)
            pool_pos += len(w)

    out_zsfs = []
    for fn_low, ents in bank_entries:
        buf = bytearray(8 + len(ents) * 16)
        buf[0:4] = b"ZSF2"
        struct.pack_into("<I", buf, 4, len(ents))
        for i, (pre8, wid) in enumerate(ents):
            off, ln = wave_offs[wid]
            w = resampled[wid]
            if len(w) >= 28 and w[:4] == b"RIFF":
                rate = struct.unpack_from("<I", w, 24)[0]
                struct.pack_into("<I", pre8, 4, rate)
            base = 8 + i * 16
            buf[base:base + 8] = pre8
            struct.pack_into("<II", buf, base + 8, off, ln)
        zp = os.path.join(zsf2_dir, fn_low)
        with open(zp, "wb") as zf:
            zf.write(buf)
        out_zsfs.append(zp)
    return waves_bin, out_zsfs


def build_voices_zva(src_dir: str, dst_zva: str, jobs: int, target_hz: int = 16000):
    if os.path.exists(dst_zva) and os.path.getsize(dst_zva) > 1024 * 1024:
        return
    src_zva = os.path.join(src_dir, "event_adx.zva")
    data = open(src_zva, "rb").read()
    assert data[:4] == b"ZVA1", "event_adx.zva invalido"
    n = struct.unpack_from("<I", data, 4)[0]
    clips = []
    for i in range(n):
        off, ln = struct.unpack_from("<II", data, 8 + i * 8)
        clips.append(data[off: off + ln] if ln > 0 else b"")

    print(f"[O4/VOZ] Reamostrando {n} falas de event_adx.zva para {target_hz} Hz IMA ADPCM...", flush=True)
    out_clips = [b""] * n
    non_empty = [(i, c, target_hz) for i, c in enumerate(clips) if len(c) >= 44]
    with cf.ProcessPoolExecutor(max_workers=jobs) as ex:
        for idx, wbytes in ex.map(resample_ima_wav, non_empty, chunksize=32):
            out_clips[idx] = wbytes

    off = 8 + n * 8
    tab = bytearray(n * 8)
    for i, w in enumerate(out_clips):
        struct.pack_into("<II", tab, i * 8, off, len(w))
        off += len(w)
    with open(dst_zva, "wb") as fh:
        fh.write(b"ZVA1" + struct.pack("<I", n) + tab)
        for w in out_clips:
            if w:
                fh.write(w)


SPLIT_SD_DIR = "games/sa1"
CARD0_ACCESS = 0x0101414E


def mif_has_dependency(path: str, clsid: int) -> bool:
    """1 se o .mif tem o class record de 8 bytes (clsid, 0) que o BREW le como dependencia."""
    try:
        with open(path, "rb") as fh:
            data = fh.read()
    except OSError:
        return False
    if len(data) < 0x20:
        return False
    table, count = struct.unpack_from("<II", data, 0x10)
    if table + (count + 1) * 4 > len(data):
        return False
    bounds = struct.unpack_from(f"<{count + 1}I", data, table)
    for start, end in zip(bounds, bounds[1:]):
        if end - start == 8 and end <= len(data):
            cls, zero = struct.unpack_from("<II", data, start)
            if cls == clsid and zero == 0:
                return True
    return False


def write_split_readme(dst_root: str, mod_id: str, mod_names: list[str]) -> None:
    mods = "\n".join(
        f"     mod/{mod_id}/{name}   (+ {name[:-4]}.sig)" for name in mod_names
    ) or f"     mod/{mod_id}/<modulo>.mod"
    text = f"""Sonic Adventure 1 - pacote dividido (instalacao no console + assets no cartao SD/USB)

1) INSTALAR NO CONSOLE (~23 MiB)
   As pastas mif/ e mod/ ficam na raiz do cartao SD (ou pendrive USB) de instalacao:
     mif/{mod_id}.mif
{mods}
   No Zeebo (porta de diagnostico ativa):
     EMAPPLET > Field Test > Memory Copy  e reinicie.
   So mif/ e mod/ sao copiados para a eNAND; e o tamanho que passa pelo ZeeboMCP
   se o jogo for aberto pela Z-Wheel (os 30-60 MB livres da NAND aguentam ~23 MiB).
   O Memory Copy le fs:/card0/ fixo (mif/mod/lctsys); se o pendrive USB cair em
   outro fs:/cardN, ele nao aparece na lista dele.

2) CARTAO/PENDRIVE DE JOGO (fica no console o tempo todo)
   A pasta games/ fica na raiz do mesmo volume (ou copie sd/games/ gerado por
   --layout split-sd para a raiz do cartao/pendrive):
     games/sa1/  (paks, mp3 grandes, zva)
   O Memory Copy ignora games/; ele nao vai para a eNAND.

3) COMO O JOGO ACHA OS ARQUIVOS
   Ao abrir um asset, o port procura primeiro em fs:/mod/{mod_id}/ (pacote unificado)
   e, se nao achar, em fs:/cardN/games/sa1/ no volume removivel. No boot o
   zcard_pick() experimenta N=0..7 (fs:/card0/games/sa1/sa1_ovl.pak ou o diretorio
   games/sa1/) e usa o primeiro que existir; sem nada, fica card0. O .mif traz a
   dependencia 0x0101414E (AEECLSID_CARD0_ACCESS) no recurso (0x5000,3) e o modulo
   pede privilegios 0xFFFF (formato do Zeebo Backup v0.12).

4) OPCIONAL (abrir pela Z-Wheel)
   Cadastrar o applet no catalogo (tt_game_info) e, se recusar por memoria,
   acrescentar 0x0BE07003 = 35403000 em mod/274755/minmemnode.dat
   (valor copiado do Ridge Racer, nao medido para o SA1).

5) DIAGNOSTICO
   O port procura o pacote em fs:/card0..card7 (o pendrive USB pode nao cair no
   card0) e grava fs:/cardN/sa1_diag.log na raiz do volume escolhido (medidas de
   leitura, sonda de escrita, slots, streams de MP3 e RAM); se o firmware negar
   escrita no volume, cai para udata/sa1_diag.log. Apague o arquivo antes de um
   teste limpo e traga o pendrive/cartao para ler o log no PC. Detalhes da build
   em ports/zeebo/docs/split-sd-e-mif-card0.md.
"""
    with open(os.path.join(dst_root, "LEIA-ME-split-sd.txt"), "w", encoding="utf-8") as fh:
        fh.write(text)


def split_sd_layout(dst_root: str, mod_id: str) -> None:
    """Reorganiza o pacote unificado montado em dst_root no layout dividido.

    install/: mif/<id>.mif e mod/<id>/<mod>.mod (+ .sig vazio se faltar, + capa .png)
    sd/: games/sa1/ com todo o resto (paks, mp3 soltos, zva, ...).
    """
    install = os.path.join(dst_root, "install")
    mif_dir = os.path.join(dst_root, "mif")
    mod_root = os.path.join(dst_root, "mod")
    mod_dir = os.path.join(mod_root, mod_id)
    install_mif = os.path.join(install, "mif")
    install_mod = os.path.join(install, "mod", mod_id)
    sd_games = os.path.join(dst_root, "sd", *SPLIT_SD_DIR.split("/"))
    for d in (install_mif, install_mod, sd_games):
        os.makedirs(d, exist_ok=True)
    for fn in sorted(os.listdir(mif_dir)):
        src = os.path.join(mif_dir, fn)
        if os.path.isfile(src):
            shutil.move(src, os.path.join(install_mif, fn))
    for fn in sorted(os.listdir(mod_dir)):
        src = os.path.join(mod_dir, fn)
        if not os.path.isfile(src):
            continue
        low = fn.lower()
        if low.endswith((".mod", ".png", ".sig")):
            shutil.move(src, os.path.join(install_mod, fn))
        else:
            shutil.move(src, os.path.join(sd_games, fn))
    for fn in os.listdir(install_mod):
        if fn.endswith(".mod"):
            sig = os.path.join(install_mod, fn[:-4] + ".sig")
            if not os.path.exists(sig):
                open(sig, "wb").close()
    mod_names = sorted(fn for fn in os.listdir(install_mod) if fn.endswith(".mod"))
    shutil.rmtree(mif_dir, ignore_errors=True)
    shutil.rmtree(mod_root, ignore_errors=True)
    mif_path = os.path.join(install_mif, f"{mod_id}.mif")
    if not mif_has_dependency(mif_path, CARD0_ACCESS):
        sys.exit(
            f"ERRO: {mif_path} nao tem a dependencia 0x{CARD0_ACCESS:08X} "
            "(rode ports/zeebo/tools/gen_mif.py atual e copie o .mif gerado)"
        )
    write_split_readme(dst_root, mod_id, mod_names)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("src_mod_dir")
    ap.add_argument("dst_game_dir")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    ap.add_argument("--bgm-max-pak-kb", type=int, default=512)
    ap.add_argument("--layout", choices=("unified", "split-sd"), default="unified",
                    help="unified: tudo em mod/<id>/ (eNAND/zeebx); split-sd: install/ minima "
                         "(mif+mod) + sd/games/sa1/ com os assets para o cartao SD frontal")
    ap.add_argument("--sync-code", action="store_true",
                    help="Atualiza apenas .mod, .mif, sa1_ovl.pak e sa1_bin.pak (ptbr.ztx) em <1 s")
    args = ap.parse_args()
    if args.sync_code and args.layout != "unified":
        sys.exit("ERRO: --sync-code so vale com --layout unified")

    src_mod = os.path.abspath(args.src_mod_dir)
    mod_id = os.path.basename(src_mod)
    src_root = os.path.abspath(os.path.join(src_mod, "..", ".."))
    dst_root = os.path.abspath(args.dst_game_dir)
    if os.path.abspath(src_root) == dst_root:
        sys.exit("ERRO: dst_game_dir nao pode sobrescrever src_root in-place!")

    dst_mif_dir = os.path.join(dst_root, "mif")
    dst_mod_dir = os.path.join(dst_root, "mod", mod_id)
    work_dir = os.path.join(dst_root, ".build_work")
    os.makedirs(dst_mif_dir, exist_ok=True)
    os.makedirs(dst_mod_dir, exist_ok=True)
    os.makedirs(work_dir, exist_ok=True)

    # Copia .mif, .mod e capa .png
    src_mif = os.path.join(src_root, "mif", f"{mod_id}.mif")
    if os.path.exists(src_mif):
        shutil.copy2(src_mif, os.path.join(dst_mif_dir, f"{mod_id}.mif"))

    by_low = {}
    for fn in os.listdir(src_mod):
        p = os.path.join(src_mod, fn)
        if os.path.isfile(p):
            by_low[fn.lower()] = p

    ovl_stems = {fn[:-4] for fn in by_low if fn.endswith(".ovl")} | {"advertise", "summary"}

    if args.sync_code:
        shutil.rmtree(work_dir, ignore_errors=True)
        ovl_items, bin_items = [], []
        for fn, p in sorted(by_low.items()):
            stem, ext = os.path.splitext(fn)
            if fn in ("sa1_tex_ptbr.pak", "sa1_tex_en.pak", "sa1_sfx_en.pak", "event_adx_en.zva"):
                shutil.copy2(p, os.path.join(dst_mod_dir, fn))
                continue
            if ext in (".adx", ".mlt", ".zsf", ".mp3", ".sfd", ".zva", ".mif", ".prs", ".pvr", ".gif", ".jpg", ".pak"):
                continue
            if fn == "event_adx.afs":
                continue
            if ext == ".mod" or fn in ("sa1n.png", "sa1g.png"):
                shutil.copy2(p, os.path.join(dst_mod_dir, os.path.basename(p)))
                continue
            if ext == ".ovl":
                ovl_items.append((fn, p))
            elif ext != ".png":
                bin_items.append((fn, p))
        for pak_name, items in [("sa1_ovl.pak", ovl_items), ("sa1_bin.pak", bin_items)]:
            if items:
                cnt, sz = write_zpak(os.path.join(dst_mod_dir, pak_name), items)
                print(f"[sync-code] {pak_name:15s}: {cnt:4d} entradas -> {sz / (1024 * 1024):6.2f} MiB", flush=True)
        final_files = [os.path.join(dp, f) for dp, _, fns in os.walk(dst_root) for f in fns]
        tot_bytes = sum(os.path.getsize(p) for p in final_files)
        print(f"[sync-code] Pronto: {len(final_files)} arquivos, {tot_bytes / (1024 * 1024):.2f} MiB")
        return

    # 1. O2: BGM + Movie MP3 (corta duplicacao intro+loop e reencoda 72k/80k)
    mp3_work = os.path.join(work_dir, "mp3")
    os.makedirs(mp3_work, exist_ok=True)
    mp3_jobs = []
    expected_mp3 = set()
    adx_stems = {fn[:-4]: p for fn, p in by_low.items() if fn.endswith(".adx")}
    for stem, adx_path in sorted(adx_stems.items()):
        kbps = 80 if stem in PRIORITY_BGM else 72
        info = adx_info(adx_path)
        if info is not None:
            rate, total, ls, le = info
            if ls > 0 and le > ls:
                intro_end = max(ls, rate // 2)
                dst1 = os.path.join(mp3_work, f"{stem}.mp3")
                dst2 = os.path.join(mp3_work, f"{stem}_lp.mp3")
                mp3_jobs.append((adx_path, by_low.get(f"{stem}.mp3"), dst1, 0, intro_end, kbps))
                mp3_jobs.append((adx_path, by_low.get(f"{stem}_lp.mp3"), dst2, ls, le, kbps))
                expected_mp3.update([f"{stem}.mp3", f"{stem}_lp.mp3"])
                continue
        dst1 = os.path.join(mp3_work, f"{stem}.mp3")
        mp3_jobs.append((adx_path, by_low.get(f"{stem}.mp3"), dst1, None, None, kbps))
        expected_mp3.add(f"{stem}.mp3")

    # Qualquer .mp3 sem .adx correspondente (ex.: audio de .sfd se nao tinha .adx)
    for fn, p in sorted(by_low.items()):
        if fn.endswith(".mp3") and fn not in expected_mp3:
            stem = fn[:-7] if fn.endswith("_lp.mp3") else fn[:-4]
            if stem not in adx_stems:
                kbps = 80 if stem in PRIORITY_BGM else 72
                dst1 = os.path.join(mp3_work, fn)
                mp3_jobs.append((None, p, dst1, None, None, kbps))
                expected_mp3.add(fn)

    print(f"[O2/MP3] Codificando {len(mp3_jobs)} faixas MP3 (split intro+loop, 72/80 kbps)...", flush=True)
    with cf.ProcessPoolExecutor(max_workers=args.jobs) as ex:
        list(ex.map(encode_mp3_one, mp3_jobs))

    # 2. O3: FMVs .sfd (2-pass MPEG-1 PS 320x240 30fps -an)
    sfd_work = os.path.join(work_dir, "sfd")
    os.makedirs(sfd_work, exist_ok=True)
    sfd_jobs = []
    for fn, p in sorted(by_low.items()):
        if fn.endswith(".sfd"):
            kbps = 800 if fn in ("slh448_1.sfd", "sah448_6.sfd") else 550
            sfd_jobs.append((p, os.path.join(sfd_work, fn), kbps))
    print(f"[O3/SFD] Codificando {len(sfd_jobs)} FMVs .sfd (320x240 30fps MPEG-1 PS 2-pass -an)...", flush=True)
    with cf.ProcessPoolExecutor(max_workers=args.jobs) as ex:
        list(ex.map(encode_sfd_one, sfd_jobs))

    # 3. O4: SFX ZSF2 global wave pool (14 kHz) + Voices event_adx.zva (16 kHz)
    waves_bin, zsf2_files = build_sfx_zsf2(src_mod, work_dir, args.jobs, target_hz=14000)
    dst_zva = os.path.join(dst_mod_dir, "event_adx.zva")
    build_voices_zva(src_mod, dst_zva, args.jobs, target_hz=16000)

    # 4. O1 + O5: Classifica todos os arquivos vivos nos containers ZPAK v1
    ovl_items, prs_items, tex_items, bin_items = [], [], [], []
    for fn, p in sorted(by_low.items()):
        stem, ext = os.path.splitext(fn)
        # O1: ignora brutos mortos e overlays ocidentais opcionais copiados ao final
        if ext in (".adx", ".mlt", ".zsf", ".mp3", ".sfd", ".zva", ".mif", ".pak"):
            continue
        if fn == "event_adx.afs":
            continue
        if ext == ".prs" and stem in ovl_stems:
            # Binario SH-4 morto coberto por overlay ARM (.ovl) e zprs_skip_next
            continue
        if ext == ".mod" or fn in ("sa1n.png", "sa1g.png"):
            shutil.copy2(p, os.path.join(dst_mod_dir, os.path.basename(p)))
            continue
        if ext == ".ovl":
            ovl_items.append((fn, p))
        elif ext == ".prs":
            prs_items.append((fn, p))
        elif ext in (".pvr", ".gif", ".jpg", ".png"):
            tex_items.append((fn, p))
        else:
            bin_items.append((fn, p))

    sfx_items = [("sfx_waves.bin", waves_bin)] + [(os.path.basename(zp), zp) for zp in zsf2_files]
    vid_items = [(os.path.basename(sp[1]), sp[1]) for sp in sfd_jobs]

    bgm_pak_items = []
    max_pak_bytes = args.bgm_max_pak_kb * 1024
    # Limpa eventuais .mp3 soltos antigos em dst_mod_dir
    for oldf in os.listdir(dst_mod_dir):
        if oldf.lower().endswith(".mp3") or oldf.lower().endswith(".pak"):
            os.remove(os.path.join(dst_mod_dir, oldf))

    loose_bgm = 0
    for fn in sorted(expected_mp3):
        mp = os.path.join(mp3_work, fn)
        if os.path.getsize(mp) <= max_pak_bytes:
            bgm_pak_items.append((fn, mp))
        else:
            shutil.copy2(mp, os.path.join(dst_mod_dir, fn))
            loose_bgm += 1

    paks = [
        ("sa1_ovl.pak", ovl_items),
        ("sa1_prs.pak", prs_items),
        ("sa1_tex.pak", tex_items),
        ("sa1_bin.pak", bin_items),
        ("sa1_sfx.pak", sfx_items),
        ("sa1_bgm.pak", bgm_pak_items),
        ("sa1_video.pak", vid_items),
    ]
    for pak_name, items in paks:
        if items:
            cnt, sz = write_zpak(os.path.join(dst_mod_dir, pak_name), items)
            print(f"[O5/ZPAK] {pak_name:15s}: {cnt:4d} entradas -> {sz / (1024 * 1024):6.2f} MiB", flush=True)

    for en_opt in ("sa1_tex_ptbr.pak", "sa1_tex_en.pak", "sa1_sfx_en.pak", "event_adx_en.zva"):
        if en_opt in by_low:
            shutil.copy2(by_low[en_opt], os.path.join(dst_mod_dir, en_opt))
            print(f"[T22/EN]  {en_opt:15s}: copiado -> {os.path.getsize(by_low[en_opt]) / (1024 * 1024):6.2f} MiB", flush=True)

    # Remove pasta temporaria de trabalho apos gerar tudo
    shutil.rmtree(work_dir, ignore_errors=True)

    if args.layout == "split-sd":
        split_sd_layout(dst_root, mod_id)
        print()
        for label, sub in (
            ("instalar no console (mif+mod)", "install"),
            ("cartao SD (sd/games/sa1)", os.path.join("sd", *SPLIT_SD_DIR.split("/"))),
        ):
            base = os.path.join(dst_root, sub)
            files = [os.path.join(dp, f) for dp, _, fns in os.walk(base) for f in fns]
            size = sum(os.path.getsize(p) for p in files)
            print(f"{label:30s}: {len(files):4d} arquivos, {size / (1024 * 1024):6.2f} MiB -> {base}")
            if sub == "install" and size > 32 * 1024 * 1024:
                print("AVISO: install/ passou de 32 MiB; o heap do console e o ZeeboMCP podem nao aguentar")
        print(f"\n=== PACOTE SPLIT-SD PRONTO: {dst_root} ===")
        print("Instrucoes em LEIA-ME-split-sd.txt")
        return

    # Relatorio final da distribuicao
    final_files = [os.path.join(dp, f) for dp, _, fns in os.walk(dst_root) for f in fns]
    tot_bytes = sum(os.path.getsize(p) for p in final_files)
    print(f"\n=== PACOTE eNAND PRONTO: {dst_root} ===")
    print(f"Arquivos totais : {len(final_files)} (de 2677 -> -{100.0 * (1 - len(final_files)/2677):.1f}%) [BGM soltos >{args.bgm_max_pak_kb}KB: {loose_bgm}]")
    print(f"Tamanho total   : {tot_bytes / (1024 * 1024):.2f} MiB (de 1524.41 MiB -> -{100.0 * (1 - tot_bytes/(1524.41*1024*1024)):.1f}%)")


if __name__ == "__main__":
    main()
