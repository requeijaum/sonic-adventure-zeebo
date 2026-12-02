#!/usr/bin/env python3
"""Traduz o SUMMARY.PRS linha a linha POR PAGINA e grava summary_pt.json.

O corpus geral (ptbr_dialog.json) foi traduzido entrada a entrada: em paginas
de resumo isso repete/desloca o texto, porque o tradutor completa frases
curtas. Aqui cada pagina vai inteira para a API, que devolve exatamente o
mesmo numero de linhas do original japones (a paginacao do jogo e fixa).
"""
import concurrent.futures as cf
import json
import os
import re
import sys
import urllib.request

repo = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.getcwd()
OUT = os.path.join(repo, "ports", "zeebo", "tools", "summary_pt.json")
CACHE = os.environ.get("SUMMARY_PT_CACHE") or os.path.join(
    os.environ.get("XDG_CACHE_HOME", os.path.expanduser("~/.cache")), "sa1z", "summary_pt_work.json")

auth = json.load(open(os.path.expanduser("~/.local/share/opencode/auth.json")))
TOK = auth["github-copilot"]["key"]
URL = "https://api.githubcopilot.com/chat/completions"
MODEL = "claude-sonnet-5"

PERSONS = ("sonic", "tails", "knuckles", "amy", "e102", "big", "supersonic")


def fnv1a_64(data: bytes) -> int:
    h = 0xCBF29CE484222325
    for b in data:
        h ^= b
        h = (h * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def parse_text_inc(path):
    import importlib.util
    spec = importlib.util.spec_from_file_location(
        "_gp", os.path.join(repo, "ports", "zeebo", "tools", "gen_ptbr.py"))
    gp = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(gp)
    return gp.parse_text_inc(path)


def load_pages():
    src = open(os.path.join(repo, "modules", "summary", "summary.c"), encoding="utf-8").read()
    defs = parse_text_inc(os.path.join(repo, "build", "gen", "modules", "summary",
                                       "summary", "text.inc"))
    pages = []
    for cn in PERSONS:
        m_l = re.search(rf"char \*{cn}_summary_lines\[\d+\] = \{{([^}}]+)\}};", src, re.S)
        m_p = re.search(rf"struct summary_page {cn}_summary_pages\[\d+\] = \{{(.*?)\n\}};", src, re.S)
        if not (m_l and m_p):
            continue
        toks = re.findall(r'(TEXT_\d+|"")', m_l.group(1))
        for pi, (cnt_s, idx_s) in enumerate(re.findall(
                r"\{[0-9.]+F,\s*(\d+),\s*&" + cn + r"_summary_lines\[(\d+)\]\}", m_p.group(1))):
            cnt, start = int(cnt_s), int(idx_s)
            ent = []
            for t in toks[start:start + cnt]:
                if t == '""' or t not in defs:
                    ent.append(None)
                    continue
                raw = defs[t]
                body = raw[1:] if raw[:1] in (9, 7) else raw
                ent.append({"hash": f"{fnv1a_64(body):016x}", "jp": raw.decode("cp932", "replace")})
            pages.append({"id": f"{cn}:{pi}", "person": cn, "page": pi, "slots": ent})
    return pages


def call(messages, max_tokens=8000, timeout=240):
    body = json.dumps({"model": MODEL, "messages": messages,
                       "max_tokens": max_tokens, "temperature": 0.3}).encode()
    req = urllib.request.Request(URL, data=body, headers={
        "Authorization": "Bearer " + TOK, "Content-Type": "application/json",
        "Copilot-Integration-Id": "vscode-chat", "Editor-Version": "vscode/1.99.0",
        "Editor-Plugin-Version": "copilot-chat/0.26.0",
        "User-Agent": "GitHubCopilotChat/0.26.0", "X-Initiator": "user"})
    with urllib.request.urlopen(req, timeout=timeout) as r:
        d = json.loads(r.read())
    return (d.get("choices") or [{}])[0].get("message", {}).get("content") or ""


SYS = ("You are a professional game localizer for Sonic Adventure (Sega Dreamcast). "
       "You translate the Japanese story summary pages into Brazilian Portuguese. "
       "Output ONLY a JSON object, no prose.")

RULES = """Each entry is one PAGE of the in-game story recap: a numbered list of
Japanese text lines, in reading order. Translate the whole page as one coherent
paragraph and split it back into EXACTLY the same number of lines.

RULES
1. Return a JSON object {"<id>": ["line 1", "line 2", ...]} with EXACTLY the same
   number of strings as jp lines, same keys, no extras.
2. Each output line MUST be <= 44 characters.
3. Read the lines in order: line N continues line N-1. Never restart, repeat or
   summarize. Do not add information that is not in the Japanese.
4. Keep the story flow: a line that ends mid-sentence gets completed by the next.
5. Character voice: Sonic confident, Tails earnest, Knuckles gruff guardian,
   Amy cheerful, Big gentle, E-102 Gamma formal/robotic (speaks in clipped
   mission-report style), Tikal gentle/archaic.
6. Terminology: "Esmeraldas do Caos", "Esmeralda Mestre", "Dr. Eggman";
   place names stay in English (Station Square, Mystic Ruins, Egg Carrier,
   Windy Valley, Emerald Coast, Casinope... use the official spellings).
7. ISO-8859-1 only: no curly quotes, no ... character, no em dash. Use - and '.
8. BRAZILIAN PORTUGUESE WITH FULL ACCENTS: você, não, é, está, também, robô, já,
   só, são, então, missão, coração, água, mãe, três, até, após, ótimo, possível.
9. Lines may start in lowercase when they continue the previous line; that is
   expected. A page that starts a sentence starts with a capital letter."""


def translate_group(pages):
    items = []
    for p in pages:
        lines = [s["jp"] for s in p["slots"] if s]
        items.append({"id": p["id"], "jp": lines})
    user = "PAGES:\n" + json.dumps(items, ensure_ascii=False) + "\n\nTranslate. JSON only."
    txt = call([{"role": "system", "content": SYS}, {"role": "user", "content": RULES + "\n\n" + user}])
    m = re.search(r"\{.*\}", txt, re.S)
    return json.loads(m.group(0)) if m else {}


def main():
    pages = load_pages()
    print("paginas:", len(pages), "| slots:", sum(len(p["slots"]) for p in pages))
    done = json.load(open(CACHE)) if os.path.exists(CACHE) else {}

    todo = [p for p in pages if p["id"] not in done]
    groups = [todo[i:i + 6] for i in range(0, len(todo), 6)]
    print("grupos:", len(groups))

    lock = __import__("threading").Lock()
    def work(g):
        for attempt in range(3):
            try:
                res = translate_group(g)
                with lock:
                    for p in g:
                        lines = res.get(p["id"])
                        if isinstance(lines, list) and len(lines) == sum(1 for s in p["slots"] if s):
                            done[p["id"]] = lines
                    json.dump(done, open(CACHE, "w"), ensure_ascii=False, indent=1)
                return
            except Exception as e:
                if attempt == 2:
                    print("FALHOU", [p["id"] for p in g], e, file=sys.stderr)
                else:
                    __import__("time").sleep(2 * (attempt + 1))

    with cf.ThreadPoolExecutor(max_workers=6) as ex:
        list(ex.map(work, groups))

    # aplica: hash -> "\t" + linha
    out = {}
    for p in pages:
        lines = done.get(p["id"])
        if not lines:
            continue
        it = iter(lines)
        for s in p["slots"]:
            if not s:
                continue
            ln = next(it, "")
            ln = ln.replace("\t", " ").replace("\x07", "").strip()
            out[s["hash"]] = "\t" + ln
    json.dump(out, open(OUT, "w"), ensure_ascii=False, indent=0, sort_keys=True)
    print("gravado:", OUT, "| entradas:", len(out))
    missing = [p["id"] for p in pages if p["id"] not in done]
    if missing:
        print("paginas sem traducao:", len(missing), missing[:10])


if __name__ == "__main__":
    main()
