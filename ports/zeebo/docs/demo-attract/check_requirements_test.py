#!/usr/bin/env python3
"""Mutações plantadas: cada defeito deve ser nomeado pela auditoria (saída com o texto esperado e rc 1).

Uma mutação só conta se a saída contiver o texto esperado; um erro de sintaxe também sai com rc 1 e não prova nada.
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

D = Path(__file__).resolve().parent

MUTATIONS = [
    ('método inválido', 'REQUIREMENTS.md', '| T | O relatório nomeia', '| X | O relatório nomeia', 'método inválido'),
    ('aceitação curta', 'REQUIREMENTS.md',
     '| O build normal (sem `SA1_TRACE`) mantém o hash `4ecbf924…`, e uma rodada com traço termina no mesmo estado final e com a mesma contagem de `rand` que uma sem traço |',
     '| ok |', 'aceitação curta'),
    ('teste fantasma', 'REQUIREMENTS.md', '| — | AT-4 |', '| — | AT-99 |', 'cita teste inexistente AT-99'),
    ('assimetria', 'REQUIREMENTS.md', '| SN-2 | G5 |', '| SN-1 | G5 |', 'não cita SN-2 de volta'),
    ('nível errado', 'REQUIREMENTS.md', '| — | AT-2 |\n| SN-4', '| — | ST-1 |\n| SN-4', 'nível errado'),
    ('Satisfaz não resolve', 'REQUIREMENTS.md', '| SN-1, SN-3 | ST-1 |', '| SN-1, SN-99 | ST-1 |', 'não resolve para SN/CON'),
    ('SN descoberta', 'REQUIREMENTS.md', '| SN-5 | ST-8 |', '| SN-1 | ST-8 |', 'nenhum LF/LQ a satisfaz'),
    ('risco sem portão', 'RISK.md', '| G3 | duas rodadas', '| G9 | duas rodadas', 'risco sem portão'),
    ('suposição sem portão', 'REQUIREMENTS.md', '| G3 | Usar o Flycast', '| — | Usar o Flycast', 'portão ausente ou inexistente'),
    ('decisão sem heading', 'README.md', '## Documentos', '## Documentos\n\nVer D-42.', 'cita D-42'),
    ('evidência fantasma', 'ARCHITECTURE.md', '## Decomposição funcional', '## Decomposição funcional\n\nVer E-77.', 'cita E-77'),
    ('risco fantasma', 'README.md', '## Documentos', '## Documentos\n\nVer R-77.', 'cita R-77'),
    ('TR com nível errado', 'TECHNOLOGY.md', '| LF-1 | IT-1 |', '| LF-1 | ST-1 |', 'nível errado'),
    ('TR Satisfaz inválido', 'TECHNOLOGY.md', '| LF-9 | IT-6 |', '| SN-1 | IT-6 |', 'não resolve para LF/LQ'),
    ('LF sem TR', 'TECHNOLOGY.md', '| LF-12 | IT-9 |', '| LF-11 | IT-9 |', 'LF-12: nenhum TR o realiza'),
    ('IT assimétrico', 'TECHNOLOGY.md', '| TR-15 | G4 |', '| TR-14 | G4 |', 'não cita TR-15 de volta'),
]


def run(path: Path) -> subprocess.CompletedProcess:
    return subprocess.run([sys.executable, str(path / 'check_requirements.py')], capture_output=True, text=True)


def main() -> int:
    base = run(D)
    if base.returncode != 0:
        print('base já falha:\n' + base.stdout)
        return 1
    bad = 0
    for name, f, old, new, expect in MUTATIONS:
        with tempfile.TemporaryDirectory() as t:
            work = Path(t) / 'p'
            shutil.copytree(D, work, ignore=shutil.ignore_patterns('__pycache__'))
            text = (work / f).read_text()
            if text.count(old) != 1:
                print(f'MUTAÇÃO MAL FORMADA: {name}: padrão aparece {text.count(old)}x em {f}')
                bad += 1
                continue
            (work / f).write_text(text.replace(old, new))
            r = run(work)
        ok = r.returncode == 1 and expect in r.stdout
        print(('ok    ' if ok else 'FALHOU'), name, '->', expect)
        bad += not ok
    print('mutações não detectadas:', bad)
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
