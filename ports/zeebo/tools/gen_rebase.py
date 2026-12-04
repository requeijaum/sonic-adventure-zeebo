#!/usr/bin/env python3
"""Reescreve os endereços fixos de RAM do Dreamcast (0x0cXXXXXX / 0x8cXXXXXX)
do código do jogo para ZDC(...), que aponta para uma arena de 16 MB.

Uso: gen_rebase.py <raiz do decomp> <saida> arquivo.c [arquivo.h ...]
Só mexe em código (comentários ficam intactos) e só nos arquivos pedidos.
O repositório guarda só este gerador, não o texto do upstream."""
import re
import sys

LIT = re.compile(r'\b0x(?:0c|8c)[0-9a-fA-F]{6}\b')
TOKEN = re.compile(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\])*"|' + LIT.pattern, re.S)


def rewrite(text):
    count = 0

    def sub(m):
        nonlocal count
        t = m.group(0)
        if LIT.fullmatch(t):
            count += 1
            return 'ZDC(%s)' % t
        return t
    return TOKEN.sub(sub, text), count


EVENT_OLD = '        event_module = EVENT_MODULE;\n'
EVENT_NEW = ('        /* zeebo: a cabeça ARM do evento sobre o binário SH-4 */\n'
             '        zevent_head(number, EVENT_MODULE);\n' + EVENT_OLD)


EVENT_UNLOAD_OLD = '        event_module = NULL;\n    }\n}\n'
EVENT_UNLOAD_NEW = ('        event_module = NULL;\n'
                    '    }\n'
                    '    event_current = -1;\n'
                    '    event_controlling = NULL;\n'
                    '}\n\n'
                    'int zevent_sanitize_orphan(void)\n'
                    '{\n'
                    '    if (event_controlling == NULL && loaded_event.thread == NULL && event_current >= 0) {\n'
                    '        int old = event_current;\n'
                    '        event_current = -1;\n'
                    '        return old;\n'
                    '    }\n'
                    '    return -1;\n'
                    '}\n')


def event_hook(path):
    """event_load lê o evento do disco (SH-4) em EVENT_MODULE; o código
    ARM do evento está no .mod, e zevent_head (zprogs.c) põe a tabela dele
    por cima, como gen_patch.py faz com advertise e summary."""
    text = open(path, encoding='utf-8').read()
    if 'zevent_head' not in text:
        assert text.count(EVENT_OLD) == 1, path
        text = text.replace(EVENT_OLD, EVENT_NEW)
        text = text.replace('#include', 'void zevent_head(int number, void *module);\n#include', 1)
    if 'zevent_sanitize_orphan' not in text:
        assert text.count(EVENT_UNLOAD_OLD) == 1, path
        text = text.replace(EVENT_UNLOAD_OLD, EVENT_UNLOAD_NEW, 1)
    open(path, 'w', encoding='utf-8').write(text)


SHT_OLD = '    shooting_scenes = *shooting_scene_file;\n'
SHT_NEW = ('    /* zeebo: ponteiros do DC de shtpath*.PRS viram enderecos ARM */\n'
           '    zshooting_fix(shooting_scene_file);\n' + SHT_OLD)


def shooting_hook(path):
    """shtpath1/2.PRS tem ponteiros absolutos do DC (a primeira palavra e cada\n    cena: path, begin, end); zshooting_fix (zrebase.c) os reloca depois da\n    leitura."""
    text = open(path, encoding='utf-8').read()
    if 'zshooting_fix' in text:
        return
    assert text.count(SHT_OLD) == 1, path
    text = text.replace(SHT_OLD, SHT_NEW)
    text = text.replace('#include', 'void zshooting_fix(void *file);\n#include', 1)
    open(path, 'w', encoding='utf-8').write(text)


def main():
    if sys.argv[1] == '--shooting-hook':
        shooting_hook(sys.argv[2])
        return
    if sys.argv[1] == '--event-hook':
        event_hook(sys.argv[2])
        return
    root, out, files = sys.argv[1], sys.argv[2], sys.argv[3:]
    import os
    total = 0
    for f in files:
        text = open(os.path.join(root, f), encoding='utf-8').read()
        new, n = rewrite(text)
        if f == 'src/stage/stage.c':
            stage_none_old = (
                '                if (start->stage == STAGE_NONE) {\n'
                '                    work->ang.y = 0;\n'
                '                    work->pos.x = 0.0F;\n'
                '                    work->pos.y = 0.0F;\n'
                '                    work->pos.z = 0.0F;\n'
                '                    break;\n'
                '                }\n'
            )
            stage_none_new = (
                '                if (start->stage == STAGE_NONE) {\n'
                '                    if (zdebug_stage_is_active() && !demo_playing &&\n'
                '                        stage_current != STAGE_PRACTICE && zstrip_debug_spawn_mode() &&\n'
                '                        zstage_debug_fallback_start(stage_current, act_current,\n'
                '                                                    &work->pos, &work->ang.y)) {\n'
                '                        break;\n'
                '                    }\n'
                '                    work->ang.y = 0;\n'
                '                    work->pos.x = 0.0F;\n'
                '                    work->pos.y = 0.0F;\n'
                '                    work->pos.z = 0.0F;\n'
                '                    break;\n'
                '                }\n'
            )
            stage_helper = (
                'extern int zdebug_stage_is_active(void);\n'
                'extern int zstrip_debug_spawn_mode(void);\n'
                'static int zstage_debug_fallback_start(Sint16 stg, Sint16 act, NJS_POINT3 *out_pos, Angle *out_ang_y)\n'
                '{\n'
                '    static struct start_point *const tables[6] = {\n'
                '        sonic_starts, tails_starts, knuckles_starts,\n'
                '        amy_starts, e102_starts, big_starts\n'
                '    };\n'
                '    int ti;\n'
                '    for (ti = 0; ti < 6; ti++) {\n'
                '        const struct start_point *sp = tables[ti];\n'
                '        for (; sp->stage != STAGE_NONE; sp++) {\n'
                '            if (sp->stage == stg && sp->act == act) {\n'
                '                *out_pos = sp->pos;\n'
                '                *out_ang_y = sp->ang_y;\n'
                '                return 1;\n'
                '            }\n'
                '        }\n'
                '    }\n'
                '    return 0;\n'
                '}\n\n'
                'void stage_place_player(struct task_work *work)\n'
            )
            assert new.count(stage_none_old) == 1, f
            assert new.count('void stage_place_player(struct task_work *work)\n') == 1, f
            new = new.replace('void stage_place_player(struct task_work *work)\n', stage_helper, 1)
            new = new.replace(stage_none_old, stage_none_new, 1)
        if f == 'src/object/download.c':
            # Em ARM32, char sem qualificador e unsigned: a soma de download_read exige signed char
            assert '        sum += *byte++;\n' in new, f
            new = new.replace('        sum += *byte++;\n', '        sum += (signed char)*byte++;\n', 1)
            new = 'void zdownload_model_fix(void *buf);\n' + new
            assert new.count('prs_decompress(prs, MODEL_A_BUFFER);\n') == 1
            new = new.replace(
                'prs_decompress(prs, MODEL_A_BUFFER);\n',
                'prs_decompress(prs, MODEL_A_BUFFER);\n'
                '        zdownload_model_fix((void *)MODEL_A_BUFFER);\n')
            new = new.replace(
                'prs_decompress(prs, MODEL_B_BUFFER);\n',
                'prs_decompress(prs, MODEL_B_BUFFER);\n'
                '        zdownload_model_fix((void *)MODEL_B_BUFFER);\n')
        dst = os.path.join(out, f)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        open(dst, 'w', encoding='utf-8').write(new)
        total += n
        print('%s: %d' % (f, n))
    print('total: %d' % total)


if __name__ == '__main__':
    main()
