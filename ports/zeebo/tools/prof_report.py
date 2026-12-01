#!/usr/bin/env python3
"""Analisa um log de execucao com tprof_win / tprof_tsk (zhud.c) e resolve cada
endereco em sa1g.elf e ovl_extract.elf para o nome exato da funcao C.

Uso:
  python3 ports/zeebo/tools/prof_report.py <log.txt> [sa1g.elf] [ovl_extract.elf]
"""
import bisect
import collections
from dataclasses import dataclass, field
import os
import re
import subprocess
import sys


@dataclass
class TaskAgg:
    incl: int = 0
    self_ms: int = 0
    calls: int = 0
    scenes: set[str] = field(default_factory=set)

STAGE_NAMES = {
    0: "Hedgehog Hammer", 1: "Emerald Coast", 2: "Windy Valley", 3: "Twinkle Park",
    4: "Speed Highway", 5: "Red Mountain", 6: "Sky Deck", 7: "Lost World",
    8: "Ice Cap", 9: "Casinopolis", 10: "Final Egg", 12: "Hot Shelter",
    15: "Chaos 0", 16: "Chaos 2", 17: "Chaos 4", 18: "Chaos 6", 19: "Perfect Chaos",
    20: "Egg Hornet", 21: "Egg Walker", 22: "Egg Viper", 23: "ZERO", 24: "E-101 Beta",
    25: "E-101mkII", 26: "Station Square", 29: "Egg Carrier Ext", 32: "Egg Carrier Int",
    33: "Mystic Ruins", 34: "Past", 35: "Twinkle Circuit", 36: "Sky Chase 1",
    37: "Sky Chase 2", 38: "Sand Hill", 39: "SS Chao Garden", 40: "EC Chao Garden",
    41: "MR Chao Garden", 42: "Chao Race", 99: "Menu/Boot",
}


def load_elf_syms(elf_path):
    """Retorna (addrs, names) ordenados para simbolos de codigo em elf_path."""
    if not os.path.exists(elf_path):
        return [], []
    out = subprocess.check_output(["arm-none-eabi-nm", "-n", elf_path], text=True)
    pairs = []
    for line in out.splitlines():
        p = line.split()
        if len(p) == 3 and p[1] in ("T", "t", "W", "w"):
            if not p[2].startswith("$"):
                pairs.append((int(p[0], 16), p[2]))
    pairs.sort()
    return [x[0] for x in pairs], [x[1] for x in pairs]


def load_ovl_syms(ovl_elf_path):
    """Mapeia cada secao .ovlc_<prog> para [(offset_na_secao, nome)]."""
    if not os.path.exists(ovl_elf_path):
        return {}
    sec_vma = {}
    sh = subprocess.check_output(["arm-none-eabi-readelf", "-SW", ovl_elf_path], text=True)
    for line in sh.splitlines():
        m = re.search(r"\[\s*\d+\]\s+(\.ovlc_\S+)\s+\S+\s+([0-9a-fA-F]+)\s+[0-9a-fA-F]+\s+([0-9a-fA-F]+)", line)
        if m:
            prog = m.group(1)[len(".ovlc_"):]
            sec_vma[prog] = (int(m.group(2), 16), int(m.group(3), 16))
    # Usa objdump -t para saber a secao exata de cada simbolo no OVERLAY!
    by_prog = collections.defaultdict(list)
    st = subprocess.check_output(["arm-none-eabi-objdump", "-t", ovl_elf_path], text=True)
    for line in st.splitlines():
        m = re.match(r"^([0-9a-fA-F]+)\s+.*?\s+(\.ovlc_(\S+))\s+[0-9a-fA-F]+\s+(\S+)$", line)
        if m:
            addr = int(m.group(1), 16)
            prog = m.group(3)
            name = m.group(4)
            if not name.startswith("$") and prog in sec_vma:
                base, sz = sec_vma[prog]
                if base <= addr < base + sz:
                    by_prog[prog].append((addr - base, name))
    out = {}
    for prog, lst in by_prog.items():
        lst.sort()
        out[prog] = ([x[0] for x in lst], [x[1] for x in lst])
    return out


def resolve_sym(sym_id, elf_tab, ovl_tabs):
    if sym_id.startswith("elf+0x"):
        off = int(sym_id[6:], 16)
        addrs, names = elf_tab
        i = bisect.bisect_right(addrs, off) - 1
        if i >= 0 and off - addrs[i] < 0x8000:
            delta = off - addrs[i]
            return f"{names[i]}+0x{delta:x}" if delta else names[i]
        return sym_id
    if sym_id.startswith("ovl:"):
        body = sym_id[4:]
        prog, _, hx = body.partition("+")
        off = int(hx, 16)
        if prog in ovl_tabs:
            addrs, names = ovl_tabs[prog]
            i = bisect.bisect_right(addrs, off) - 1
            if i >= 0 and off - addrs[i] < 0x8000:
                delta = off - addrs[i]
                return f"{prog}:{names[i]}" + (f"+0x{delta:x}" if delta else "")
        return f"{prog}+0x{off:x}"
    return sym_id


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    log_path = sys.argv[1]
    elf_path = sys.argv[2] if len(sys.argv) > 2 else "build/zeebo/sa1g.elf"
    ovl_path = sys.argv[3] if len(sys.argv) > 3 else "build/zeebo/game/ovl_extract.elf"

    elf_tab = load_elf_syms(elf_path)
    ovl_tabs = load_ovl_syms(ovl_path)

    scenes = collections.OrderedDict()
    tasks_global: dict[str, TaskAgg] = collections.defaultdict(TaskAgg)
    tasks_by_scene = collections.defaultdict(lambda: collections.defaultdict(lambda: [0, 0, 0]))
    cur_scene_key = None

    win_re = re.compile(
        r"tprof_win why=(\S+) t=(\d+) win=(\d+) f=(\d+) mode=(\d+) stg=(\d+)-(\d+) "
        r"ev=(\d+) ovl=(\S+) vs=(\d+)/(\d+)/(\d+) pk=(\d+) "
        r"cpu=(\d+),(\d+),(\d+),(\d+),(\d+),(\d+),(\d+) "
        r"gpu=(\d+),(\d+),(\d+),(\d+),(\d+) "
        r"drw=(\d+),(\d+),(\d+) vrt=(\d+),(\d+) mc=(\d+) ram=(\d+)"
    )
    tsk_re = re.compile(
        r"tprof_tsk rank=(\d+) kind=([SD]) sym=(\S+) ui=(\S+) "
        r"incl=(\d+) self=(\d+) calls=(\d+) stg=(\d+)-(\d+) ovl=(\S+)"
    )

    total_win_ms = 0
    total_frames = 0
    with open(log_path, encoding="utf-8", errors="replace") as f:
        for line in f:
            mw = win_re.search(line)
            if mw:
                why = mw.group(1)
                t_ms, win_ms, nf, mode, stg, act, ev = map(int, mw.groups()[1:8])
                ovl = mw.group(9)
                vs2, vs3, vs4, pk = map(int, mw.groups()[9:13])
                cpu = list(map(int, mw.groups()[13:20]))
                gpu = list(map(int, mw.groups()[20:25]))
                drw = list(map(int, mw.groups()[25:28]))
                vrt = list(map(int, mw.groups()[28:30]))
                mc, ram = int(mw.group(31)), int(mw.group(32))

                stg_label = STAGE_NAMES.get(stg, f"Stage {stg}")
                if mode == 8 or cpu[6] > 0:
                    skey = f"FMV Movie (mode={mode})"
                elif ev > 0:
                    skey = f"Cutscene ev{ev:04x} ({stg_label} {stg}-{act}, {ovl})"
                elif mode in (4, 5):
                    skey = f"{'Action' if mode == 4 else 'Field'}: {stg_label} {stg}-{act} ({ovl})"
                else:
                    skey = f"Menu/Logo (mode={mode}, {ovl})"
                cur_scene_key = skey
                s = scenes.setdefault(skey, {
                    "win_ms": 0, "f": 0, "vs2": 0, "vs3": 0, "vs4": 0, "pk": 0,
                    "cpu": [0]*7, "gpu": [0]*5, "drw_sum": [0]*3, "vrt_sum": [0]*2,
                    "mc_sum": 0, "ram_min": 10**9, "wins": 0,
                })
                s["win_ms"] += win_ms
                s["f"] += nf
                s["vs2"] += vs2
                s["vs3"] += vs3
                s["vs4"] += vs4
                s["pk"] = max(s["pk"], pk)
                for i in range(7):
                    s["cpu"][i] += cpu[i]
                for i in range(5):
                    s["gpu"][i] += gpu[i]
                for i in range(3):
                    s["drw_sum"][i] += drw[i] * nf
                for i in range(2):
                    s["vrt_sum"][i] += vrt[i] * nf
                s["mc_sum"] += mc * nf
                s["ram_min"] = min(s["ram_min"], ram)
                s["wins"] += 1
                total_win_ms += win_ms
                total_frames += nf
                continue

            mt = tsk_re.search(line)
            if mt:
                kind = mt.group(2)
                sym_id = mt.group(3)
                incl, self_ms, calls = map(int, mt.groups()[4:7])
                fn_name = resolve_sym(sym_id, elf_tab, ovl_tabs)
                full_k = f"[{kind}] {fn_name}"
                g = tasks_global[full_k]
                g.incl += incl
                g.self_ms += self_ms
                g.calls += calls
                if cur_scene_key:
                    g.scenes.add(cur_scene_key)
                    sc = tasks_by_scene[cur_scene_key][full_k]
                    sc[0] += incl
                    sc[1] += self_ms
                    sc[2] += calls

    print(f"=== RELATORIO DE PERFIL SA1-ZEEBO ({total_win_ms/1000:.1f}s amostrados, {total_frames} quadros) ===\n")
    print("1. RESUMO POR CENA / DEMO ATTRACT")
    print("-" * 118)
    hdr = f"{'Cena / Estagio':38s} | {'Seg':>5s} | {'FPS':>4s} | {'Work':>5s} | {'Pk':>4s} | {'Step':>4s} {'ZLiv':>4s} {'IO/F':>4s} | {'GL3D':>4s} {'GLTr':>4s} {'TexU':>4s} | {'Drw':>4s} {'V3D':>5s} {'MC':>2s} | {'3V/4V+':>7s}"
    print(hdr)
    print("-" * 118)
    for skey, s in scenes.items():
        nf = max(1, s["f"])
        sec = s["win_ms"] / 1000.0
        fps = nf / sec if sec > 0 else 0
        c = [x / nf for x in s["cpu"]]
        g = [x / nf for x in s["gpu"]]
        work = sum(c) + sum(g[:4])
        drw_pf = sum(s["drw_sum"]) // nf
        v3d_pf = s["vrt_sum"][0] // nf
        mc_pf = s["mc_sum"] // nf
        io_fmv = c[4] + c[5] + c[6]
        drops = f"{s['vs3']}/{s['vs4']}"
        print(f"{skey[:38]:38s} | {sec:5.1f} | {fps:4.1f} | {work:5.1f} | {s['pk']:4d} | "
              f"{c[0]+c[1]:4.1f} {c[2]:4.1f} {io_fmv:4.1f} | {g[0]:4.1f} {g[2]:4.1f} {g[3]:4.1f} | "
              f"{drw_pf:4d} {v3d_pf:5d} {mc_pf:2d} | {drops:>7s}")

    print("\n2. TOP 25 FUNCOES DE TASK RAIZ POR TEMPO PROPRIO DE CPU (SELF MS ACUMULADO)")
    print("-" * 118)
    print(f"{'#':>2s} | {'Funcao C Resolvida':44s} | {'Self ms':>8s} | {'Incl ms':>8s} | {'Calls':>7s} | {'Self/Call':>9s} | {'Cenas onde domina'}")
    print("-" * 118)
    ranked_self = sorted(tasks_global.items(), key=lambda kv: (kv[1].self_ms, kv[1].incl), reverse=True)
    for idx, (fn, g) in enumerate(ranked_self[:25], 1):
        spc = g.self_ms / max(1, g.calls)
        sc_str = ", ".join(sorted(g.scenes))[:34]
        print(f"{idx:2d} | {fn[:44]:44s} | {g.self_ms:8d} | {g.incl:8d} | {g.calls:7d} | {spc:7.3f}ms | {sc_str}")

    print("\n3. TOP 20 FUNCOES DE TASK RAIZ POR CUSTO INCLUSIVO (CPU + 3D ZLIVE + GL)")
    print("-" * 118)
    ranked_incl = sorted(tasks_global.items(), key=lambda kv: kv[1].incl, reverse=True)
    for idx, (fn, g) in enumerate(ranked_incl[:20], 1):
        sub_m = max(0, g.incl - g.self_ms)
        print(f"{idx:2d} | {fn[:44]:44s} | incl={g.incl:6d}ms (self={g.self_ms:6d}ms + 3D/GL={sub_m:6d}ms) | calls={g.calls:7d}")


if __name__ == "__main__":
    main()
