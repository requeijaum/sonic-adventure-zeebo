#!/usr/bin/env python3
"""Alinha os nomes proprios do corpus PT-BR (ptbr_dialog.json, campo "pt") aos nomes usados nas texturas
PT-BR do mod "A Aventura de Sonic (DUB)" (CEGA), com concordancia de artigo/contracao.

  python3 ports/zeebo/tools/align_ptbr_names.py            # so relata (dry-run)
  python3 ports/zeebo/tools/align_ptbr_names.py --apply    # grava ptbr_dialog.json (formato indent=0 preservado)

Idempotente. Nao mexe em en/es. gen_ptbr.py (CURATED_TRILINGUAL) foi ajustado a mao.
"""
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PATH = os.path.join(HERE, 'ptbr_dialog.json')
SUMMARY = os.path.join(HERE, 'summary_pt.json')   # hash -> texto PT (paginas de resumo)

# termo EN -> (nome do mod, genero: m|f|mp|fp)
TERMS = {
    'Station Square': ('Capital Terminal', 'f'),
    'Mystic Ruins': ('Ruínas Místicas', 'fp'),
    'Egg Carrier': ('Egg Cargueiro', 'm'),
    'Twinkle Park': ('Pisca-Parque', 'm'),
    'Twinkle Circuit': ('Pisca-Pista', 'f'),
    'Sky Deck': ('Convés Aéreo', 'm'),
    'Hot Shelter': ('Abrigo Ardente', 'm'),
    'Windy Valley': ('Vale Ventania', 'm'),
    'Casinopolis': ('Cassinolândia', 'f'),
    'Red Mountain': ('Monte Magma', 'm'),
    'Ice Cap': ('Pico Nevasca', 'm'),
    'Emerald Coast': ('Praia Esmeralda', 'f'),
    'Lost World': ('Mundo Perdido', 'm'),
    'Final Egg': ('Egg Final', 'm'),
    'Speed Highway': ('Rodovia Veloz', 'f'),
    'Chaos': ('Caos', 'm'),   # o mod usa Caos (texturas dos chefes e dialogo)
}
# preposicao sem artigo -> forma com artigo, por genero
PREP = {
    'm': {'de': 'do', 'em': 'no', 'a': 'ao', 'para': 'para o', 'por': 'pelo', 'até': 'até o', 'com': 'com o',
          'sobre': 'sobre o', 'como': 'como o', 'contra': 'contra o', 'sem': 'sem o', 'ate': 'ate o'},
    'f': {'de': 'da', 'em': 'na', 'a': 'à', 'para': 'para a', 'por': 'pela', 'até': 'até a', 'com': 'com a',
          'sobre': 'sobre a', 'como': 'como a', 'contra': 'contra a', 'sem': 'sem a', 'ate': 'ate a'},
    'mp': {'de': 'dos', 'em': 'nos', 'a': 'aos', 'para': 'para os', 'por': 'pelos', 'até': 'até os', 'com': 'com os',
           'sobre': 'sobre os', 'como': 'como os', 'contra': 'contra os', 'sem': 'sem os', 'ate': 'ate os'},
    'fp': {'de': 'das', 'em': 'nas', 'a': 'às', 'para': 'para as', 'por': 'pelas', 'até': 'até as', 'com': 'com as',
           'sobre': 'sobre as', 'como': 'como as', 'contra': 'contra as', 'sem': 'sem as', 'ate': 'ate as'},
}
# ajustes de concordancia que a regra nao enxerga (adjetivo depois do nome)
MANUAL = [('a Cassinolândia parece divertido', 'a Cassinolândia parece divertida')]
ART = {'m': 'o', 'f': 'a', 'mp': 'os', 'fp': 'as'}
# palavras que ja trazem artigo/determinante: (m, f, mp, fp) equivalentes p/ trocar se o genero estiver errado
GROUPS = [('o', 'a', 'os', 'as'), ('do', 'da', 'dos', 'das'), ('no', 'na', 'nos', 'nas'), ('ao', 'à', 'aos', 'às'),
          ('pelo', 'pela', 'pelos', 'pelas'), ('este', 'esta', 'estes', 'estas'), ('esse', 'essa', 'esses', 'essas'),
          ('neste', 'nesta', 'nestes', 'nestas'), ('nesse', 'nessa', 'nesses', 'nessas'),
          ('deste', 'desta', 'destes', 'destas'), ('desse', 'dessa', 'desses', 'dessas'),
          ('num', 'numa', 'nuns', 'numas'), ('um', 'uma', 'uns', 'umas'), ('pro', 'pra', 'pros', 'pras')]
# verbos/palavras apos os quais o nome pede artigo (insercao so nesses casos; o resto fica sem artigo e vai p/ revisao)
INSERT_AFTER = {'destruir', 'salvar', 'transformar', 'explorar', 'invadir', 'proteger', 'visitar', 'mas', 'toda', 'todo', 'cidade'}
IDX = {'m': 0, 'f': 1, 'mp': 2, 'fp': 3}
ART_FORMS = {w: (g, i) for g in GROUPS for i, w in enumerate(g)}


def fix_one(text, term, new, gender):
    out = []; pos = 0; notes = []
    pat = re.compile(re.escape(term))
    for m in pat.finditer(text):
        s, e = m.start(), m.end()
        pre = text[:s]
        q = ''
        mq = re.search(r"(['\"“‘]+)$", pre)
        if mq:
            q = mq.group(1); pre_core = pre[:-len(q)]
        else:
            pre_core = pre
        mw = re.search(r"([A-Za-zÀ-ÿ]+)(\s+)$", pre_core)
        rep_new = new
        start_cut = s
        prefix_repl = None
        if mw:
            w = mw.group(1); wl = w.lower()
            prep_a = False
            if wl == 'a':
                mp_ = re.search(r"([A-Za-zÀ-ÿ]+)\s+$", pre_core[:len(pre_core) - len(mw.group(0))] + ' ')
                pw = mp_.group(1).lower() if mp_ else ''
                prep_a = gender in ('fp', 'mp') or pw.endswith('r') or pw in ('destino', 'rumo', 'volta', 'chegada', 'chegamos', 'cheguei')
            if wl in ART_FORMS and not prep_a:
                g, i = ART_FORMS[wl]
                want = g[IDX[gender]]
                if wl != want:
                    prefix_repl = (len(pre_core) - len(mw.group(0)), len(pre_core) - len(mw.group(2)), want if w[0].islower() else want.capitalize())
                    notes.append('artigo %s->%s' % (w, want))
            elif wl in PREP[gender]:
                want = PREP[gender][wl]
                prefix_repl = (len(pre_core) - len(mw.group(0)), len(pre_core) - len(mw.group(2)), want if w[0].islower() else want.capitalize())
                notes.append('%s->%s' % (w, want))
            else:
                if wl in INSERT_AFTER:
                    rep_new = ART[gender] + ' ' + new
                    notes.append('+artigo(%s)' % wl)
                else:
                    notes.append('SEM-ARTIGO(%s)' % wl)
        # anexa
        if prefix_repl:
            a, b, r = prefix_repl
            out.append(text[pos:a]); out.append(r); out.append(text[b:s])
        else:
            out.append(text[pos:s])
        out.append(rep_new); pos = e
    out.append(text[pos:])
    return ''.join(out), notes


def align_text(pt):
    new_pt = pt; notes = []
    for term, (new, g) in TERMS.items():
        if term in new_pt:
            new_pt, nt = fix_one(new_pt, term, new, g)
            notes += nt
    for a_, b_ in MANUAL:
        new_pt = new_pt.replace(a_, b_)
    return new_pt, notes


def main():
    apply = '--apply' in sys.argv
    total = 0
    for path, getter in ((PATH, 'dialog'), (SUMMARY, 'summary')):
        if not os.path.isfile(path):
            continue
        d = json.loads(open(path, encoding='utf8').read())
        changed = 0
        for h, row in d.items():
            pt = (row.get('pt') or '') if getter == 'dialog' else row
            new_pt, notes = align_text(pt)
            if new_pt != pt:
                changed += 1
                print('%s %s\n  - %s\n  + %s\n  (%s)' % (os.path.basename(path), h, pt.replace('\n', '|'), new_pt.replace('\n', '|'), ', '.join(notes)))
                if apply:
                    if getter == 'dialog':
                        row['pt'] = new_pt
                    else:
                        d[h] = new_pt
        print('%s: %d linhas alteradas' % (os.path.basename(path), changed))
        total += changed
        if apply and changed:
            open(path, 'w', encoding='utf8').write(json.dumps(d, ensure_ascii=False, indent=0))
    print('total: %d' % total)


if __name__ == '__main__':
    main()
