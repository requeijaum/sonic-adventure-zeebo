#!/usr/bin/env python3
"""Cópias remendadas de três fontes do decomp para ARM32.

Uso: gen_patch.py <raiz do decomp> <saida>
Cada remendo troca um trecho exato; se o trecho sumir (upstream mudou), falha.
O repositório guarda só este gerador, não o texto do upstream.

- src/collision/polygon.c: 9 guardas NONMATCHING só valem no console; usa-se
  marks.console() do próprio decomp para tomar o lado enviado do jogo.
- src/system/frame.c: as esperas de vsync chamam native_vsync() (SITES do decomp).
- src/save/card.c: o alias de light_ry/light_rz era asm estendido no escopo do
  arquivo com a sintaxe do SH-4; vira asm básico com .set de ARM.
- sdk/include/shinobi.h: syCacheICI chamava um endereço P2 do SH-4; vira no-op.
- engine/native/mesh.c: P32 marca ponteiro de 32 bits; em ARM já é.
"""
import os
import re
import sys

# os arquivos que game.mk compila com -DDREAMCAST (ver o roadmap, opção C)
DC_SET = ['sdk/ninja/njDraw.c', 'sdk/ninja/njDrawLine2D.c',
          'sdk/ninja/njDrawLine3D.c', 'sdk/ninja/njDrawPolygon2D.c', 'sdk/ninja/njDebug.c',
          'engine/dc/sprite.c']

# o print do Ninja (njPrintC etc.) escreve nas store queues do SH-4
# (QACR0/1 em 0xff000038, 0xe0000000+): no ARM isso para o jogo. Aqui cada
# caractere vai para zlive.c (zlive_character) e as store queues somem.
# o texto do jogo (text.c) escreve nas store queues do SH-4: TEXT_OPEN aponta
# QACR0/1 e text_sq para 0xe0000000+, e no ARM isso falha (o aviso do cartao
# de memoria, text_print_front, derrubava o jogo depois da fase). Aqui os
# vertices vao para um rascunho; as celulas seguem por present_record
TEXT_OPEN_OLD = '    text_list_ptr =                                                            \\\n        (Uint32)(&_nj_vertex_buffer_)->pCurrentPtr[KM_TRANS_POLYGON];          \\\n    text_list_top = text_list_ptr & LIST_TOP;                                  \\\n    text_sq_area = SQ_AREA(text_list_ptr);                                     \\\n    QACR0 = text_sq_area;                                                      \\\n    QACR1 = text_sq_area;                                                      \\\n    text_sq = (Uint8 *)(SQ_BASE | (text_list_ptr & SQ_ADDRESS));               \\\n'
TEXT_OPEN_NEW = ('    text_sq = ztext_sq;                                                        \\\n')
TEXT_CLOSE_OLD = '    (text_record(),                                                            \\\n     (&_nj_vertex_buffer_)->pCurrentPtr[KM_TRANS_POLYGON] =                    \\\n         (Uint32 *)(((Uint32)text_sq & SQ_ADDRESS) | text_list_top))'
DC_PATCHES = {
    'sdk/ninja/njDebug.c': [
        ('#define PRINT_OPEN()                                                           \\\n'
         '    _nj_current_texture = -2;                                                  \\\n',
         '#define PRINT_OPEN() _nj_current_texture = -2;\n'
         '#define PRINT_OPEN_SH4()                                                       \\\n'
         '    _nj_current_texture = -2;                                                  \\\n'),
        ('#define PRINT_CLOSE()                                                          \\\n',
         '#define PRINT_CLOSE() ((void)0)\n'
         '#define PRINT_CLOSE_SH4()                                                      \\\n'),
        ('    sa1_live_sq = print_sq;\n    sa_present_live(SA_DC_ENGINE, &draw);\n    print_sq = sa1_live_sq;\n',
         '    extern void zlive_character(const void *, Uint8);\n'
         '    (void)draw;\n    zlive_character(&state, (Uint8)c);\n'),
    ],
}

# o tempo de cada step/draw de task raiz, por endereço (zhud.c). Quando
# zprof_mode == 0 (padrao), nenhum relogio e lido e o hash_ref fica identico.
PRESENT_PROF = [
    ('#define TSTR (*(volatile Uint8 *)0xffd80004)\n',
     'extern Uint8 ztmu_tstr;\n#define TSTR ztmu_tstr\n'),
    ('#include <ninja.h>\n',
     '#include <ninja.h>\n'
     'extern int zprof_mode;\n'
     'void zprof_task_begin(void *fn, int is_draw);\n'
     'void zprof_task_end(int is_draw);\n'
     '#define ZPROF_STEP_BEGIN(f, o) do { if (__builtin_expect(zprof_mode != 0, 0) && (o) == 0) zprof_task_begin((void *)(f), 0); } while (0)\n'
     '#define ZPROF_STEP_END(o)      do { if (__builtin_expect(zprof_mode != 0, 0) && (o) == 0) zprof_task_end(0); } while (0)\n'
     '#define ZPROF_DRAW_BEGIN(f)    do { if (__builtin_expect(zprof_mode != 0, 0)) zprof_task_begin((void *)(f), 1); } while (0)\n'
     '#define ZPROF_DRAW_END()       do { if (__builtin_expect(zprof_mode != 0, 0)) zprof_task_end(1); } while (0)\n'),
    ('    if (keeping == KEEP_FIRST && frame_step == 0) {\n'
     '        step_measured(task, step);\n'
     '    } else {\n'
     '        step(task);\n'
     '    }\n'
     '    present_task = outer;',
     '    ZPROF_STEP_BEGIN(step, outer);\n'
     '    if (keeping == KEEP_FIRST && frame_step == 0) {\n'
     '        step_measured(task, step);\n'
     '    } else {\n'
     '        step(task);\n'
     '    }\n'
     '    ZPROF_STEP_END(outer);\n'
     '    present_task = outer;'),
    ('            draw(task);\n            present_wide(WIDE_MIDDLE, FALSE);\n        }\n        return;',
     '            ZPROF_DRAW_BEGIN(draw);\n            draw(task);\n            ZPROF_DRAW_END();\n            present_wide(WIDE_MIDDLE, FALSE);\n        }\n        return;'),
]

PATCHES = {
    'src/draw/text.c': [
        ('static Uint32 text_sq_area;\n',
         'static Uint32 text_sq_area;\n'
         'static Uint8 ztext_sq[16384] __attribute__((aligned(32)));\n'),
        (TEXT_OPEN_OLD, TEXT_OPEN_NEW),
        (TEXT_CLOSE_OLD, '    text_record()')],
    'src/save/card.c': [(
        '__asm__("\\t.global\\t_light_ry\\n"\n'
        '        "\\t.type\\t_light_ry, @object\\n"\n'
        '        "\\t.size\\t_light_ry, 4\\n"\n'
        '        "\\t.set\\t_light_ry, %a0\\n"\n'
        '        "\\t.global\\t_light_rz\\n"\n'
        '        "\\t.type\\t_light_rz, @object\\n"\n'
        '        "\\t.size\\t_light_rz, 4\\n"\n'
        '        "\\t.set\\t_light_rz, %a1\\n"\n'
        '        :\n'
        '        : "i"(&light_ry), "i"(&light_rz));\n',
        '/* light_ry fica em 0x5a0 de sources_file (static assert acima), light_rz 4\n'
        ' * bytes depois; ARM não prefixa o nome com sublinhado */\n'
        '__asm__("\\t.global\\tlight_ry\\n"\n'
        '        "\\t.set\\tlight_ry, sources_file+0x5a0\\n"\n'
        '        "\\t.global\\tlight_rz\\n"\n'
        '        "\\t.set\\tlight_rz, sources_file+0x5a4\\n");\n'),
        ('static char card_library_work[BUM_WORK_SIZE(BUD_CAPACITY_128KB, 1)];\n',
         'static char card_library_work[32]; /* zeebo: buInit ignora work */\n'
         'extern int zstrip_dlc_mode(void);\n'),
        ('    int differs;\n    char file[16];\n\n    if (save_disabled) {\n        return -1;\n    }\n',
         '    int differs;\n    char file[16];\n\n    if (save_disabled && !zstrip_dlc_mode()) {\n        return -1;\n    }\n'),
        ('    newest = -1;\n    if (save_disabled) {\n        return -1;\n    }\n',
         '    newest = -1;\n    if (save_disabled && !zstrip_dlc_mode()) {\n        return -1;\n    }\n'),
        ('    image = FILE_IMAGE;\n    if (save_disabled) {\n        return -1;\n    }\n',
         '    image = FILE_IMAGE;\n    if (save_disabled && !zstrip_dlc_mode()) {\n        return -1;\n    }\n')],
    'src/system/sbinit.c': [
        ('static Uint8 pad_recv_buffer[PAD_BUFFER_SIZE + 32];\n'
         'static Uint8 pad_send_buffer[PAD_BUFFER_SIZE + 32];\n'
         'static Uint8 gd_work[GDFS_WORK_SIZE(GD_FILES) + 32];\n'
         'static Uint8 gd_directory[GDFS_DIRREC_SIZE(GD_ENTRIES) + 32];\n',
         'static Uint8 pad_recv_buffer[32]; /* zeebo: pdInitPeripheral e gdFsInit ignoram */ \n'
         'static Uint8 pad_send_buffer[32];\n'
         'static Uint8 gd_work[32];\n'
         'static Uint8 gd_directory[32];\n')],
    'modules/advertise/dialog.c': [
        ('static char dialog_pixels[(512 * 512 * 2) + 32];\n',
         'extern char zdialog_pixels[(512 * 512 * 2) + 32]; /* compartilhado advertise/summary */\n'
         'extern const char *zloc_translate(const char *text);\n'
         '#define dialog_pixels zdialog_pixels\n'),
        ('    for (; i < work->spec.count; i++) {\n'
         '        if ((int)strlen(work->spec.lines[i]) > longest) {\n'
         '            longest = strlen(work->spec.lines[i]);\n'
         '        }\n'
         '    }\n'
         '    width = longest * CHARACTER_WIDTH / CHARACTER_BYTES;\n',
         '    { int any_ascii = 0;\n'
         '    for (; i < work->spec.count; i++) {\n'
         '        const char *tl = zloc_translate(work->spec.lines[i]);\n'
         '        int l = (int)strlen(tl);\n'
         '        if (tl != work->spec.lines[i]) any_ascii = 1;\n'
         '        if (l > longest) longest = l;\n'
         '    }\n'
         '    width = any_ascii ? (longest * 14 + 24) : (longest * CHARACTER_WIDTH / CHARACTER_BYTES);\n'
         '    if (width > 480) width = 480;\n'
         '    }\n')],
    'src/system/util.c': [
        ('#include "system/util.h"\n',
         '#include "system/util.h"\n'
         '#include "zbitmap_clip.h"\n'
         'extern const char *zloc_translate(const char *text);\n'
         'extern int zloc_utf8_width(int code, const unsigned char *font_widths);\n'
         'extern const unsigned char *zloc_utf8_glyph(int code, const unsigned char *font_ascii_bytes,\n'
         '                                            const unsigned char *font_widths);\n'),
        # celula de glifo que passa da borda direita ou comeca a esquerda de 0: recorta (zbitmap_clip.h)
        ('    if (bitmap->cursor_y < bitmap->texture_height &&\n'
         '        bitmap->cursor_y + GLYPH_SIZE - 1 >= 0) {\n'
         '        pixel = bitmap->pixels + bitmap->cursor_x +\n',
         '    if (bitmap->cursor_x < 0 || bitmap->cursor_x + GLYPH_SIZE > texture_width) {\n'
         '        zbitmap_clip_glyph(bitmap->pixels, texture_width, bitmap->texture_height,\n'
         '                           bitmap->cursor_x, bitmap->cursor_y, (const unsigned char *)glyph,\n'
         '                           GLYPH_SIZE, GLYPH_ROW, ink[1]);\n'
         '    } else if (bitmap->cursor_y < bitmap->texture_height &&\n'
         '        bitmap->cursor_y + GLYPH_SIZE - 1 >= 0) {\n'
         '        pixel = bitmap->pixels + bitmap->cursor_x +\n'),
        # texto centralizado mais largo que o bitmap: nunca comeca antes da coluna 0
        ('        bitmap->cursor_x = (bitmap->width - width) / 2;\n',
         '        bitmap->cursor_x = (bitmap->width - width) / 2;\n'
         '        if (bitmap->cursor_x < 0) {\n'
         '            bitmap->cursor_x = 0;\n'
         '        }\n'),
        ('    x = (bitmap->width - widest) / 2;\n',
         '    x = (bitmap->width - widest) / 2;\n'
         '    if (x < 0) {\n'
         '        x = 0;\n'
         '    }\n'),
        ('static const Uint8 *font_glyph(int code)\n'
         '{\n'
         '    int row;\n'
         '    int index;\n'
         '\n'
         '    if (code < 0x100) {\n',
         'static const Uint8 *font_glyph(int code)\n'
         '{\n'
         '    int row;\n'
         '    int index;\n'
         '\n'
         '    if ((code & 0xfe00) == 0xc200) {\n'
         '        const unsigned char *ug = zloc_utf8_glyph(code, (const unsigned char *)font_ascii,\n'
         '                                                  (const unsigned char *)font_widths);\n'
         '        if (ug != NULL) return (const Uint8 *)ug;\n'
         '    }\n'
         '    if (code < 0x100) {\n'),
        ('static int font_width(int code)\n'
         '{\n'
         '    if (code < 0x100) {\n',
         'static int font_width(int code)\n'
         '{\n'
         '    if ((code & 0xfe00) == 0xc200) {\n'
         '        int uw = zloc_utf8_width(code, (const unsigned char *)font_widths);\n'
         '        if (uw > 0) return uw;\n'
         '    }\n'
         '    if (code < 0x100) {\n'),
        ('void bitmap_print(struct bitmap *bitmap, const char *text)\n'
         '{\n'
         '    int code;\n',
         'void bitmap_print(struct bitmap *bitmap, const char *text)\n'
         '{\n'
         '    int code;\n'
         '\n'
         '    text = zloc_translate(text);\n'),
        ('        bitmap_print_centered(&choice->bitmap, *lines++);\n',
         '        bitmap_print_centered(&choice->bitmap, zloc_translate(*lines++));\n'),
        ('struct thread *bitmap_choose(const char *text)\n'
         '{\n'
         '    struct thread *thread;\n',
         'struct thread *bitmap_choose(const char *text)\n'
         '{\n'
         '    struct thread *thread;\n'
         '\n'
         '    text = zloc_translate(text);\n'),
        # janela de mensagens de ate 4 linhas (512x128, MESSAGE_HEIGHT 108). Com 1-2 linhas fica
        # exatamente como no original (faixa de 52 px a partir de MESSAGE_Y); a 3a e a 4a linha
        # fazem a janela crescer para CIMA (zmsg_extra), nunca para baixo da borda da tela.
        ('#define MESSAGE_HEIGHT 52\n',
         '#define MESSAGE_HEIGHT 108 /* zeebo: 4 linhas (3 x 28 + 24) */\n'
         '#define MESSAGE_BASE_HEIGHT 52 /* altura de 2 linhas, a do original */\n'),
        ('#define MESSAGE_TEXTURE_PIXELS (512 * 64)\n',
         '#define MESSAGE_TEXTURE_PIXELS (512 * 128)\n'),
        ('void bitmap_draw(struct bitmap *bitmap)\n'
         '{\n',
         '/* zeebo: quanto a janela de mensagens sobe alem das 2 linhas originais, conforme o texto ja\n'
         ' * impresso (cursor_y = topo da ultima linha). 0 em qualquer outro bitmap. */\n'
         'static int zmsg_extra(const struct bitmap *bitmap)\n'
         '{\n'
         '    int extra;\n'
         '    int last;\n'
         '\n'
         '    if (bitmap->index != MESSAGE_TEXTURE || bitmap->texture_height <= 64) {\n'
         '        return 0;\n'
         '    }\n'
         '    last = bitmap->cursor_y;\n'
         '    if (bitmap->cursor_x == 0 && last >= GLYPH_SIZE + bitmap->line_spacing) {\n'
         '        last -= GLYPH_SIZE + bitmap->line_spacing; /* texto terminado em \\n: a linha vazia nao conta */\n'
         '    }\n'
         '    extra = last + GLYPH_SIZE - MESSAGE_BASE_HEIGHT;\n'
         '    if (extra < 0) {\n'
         '        extra = 0;\n'
         '    }\n'
         '    if (extra > MESSAGE_HEIGHT - MESSAGE_BASE_HEIGHT) {\n'
         '        extra = MESSAGE_HEIGHT - MESSAGE_BASE_HEIGHT;\n'
         '    }\n'
         '    return extra;\n'
         '}\n'
         '\n'
         'void bitmap_draw(struct bitmap *bitmap)\n'
         '{\n'),
        ('    x = bitmap->x;\n'
         '    y = bitmap->y;\n'
         '    right = x + bitmap->texture_width;\n',
         '    x = bitmap->x;\n'
         '    y = bitmap->y - zmsg_extra(bitmap);\n'
         '    right = x + bitmap->texture_width;\n'),
        ('        points[1].y = points[2].y = y + bitmap->height + 4.0F;\n',
         '        points[1].y = points[2].y = y +\n'
         '            (bitmap->index == MESSAGE_TEXTURE && bitmap->texture_height > 64\n'
         '                 ? MESSAGE_BASE_HEIGHT + zmsg_extra(bitmap)\n'
         '                 : bitmap->height) + 4.0F;\n')],
    'src/player/sonic.c': [
        ('#include "sound/sound.h"\n',
         '#include "sound/sound.h"\n#include "sound/stream.h"\n#include "progress/demo.h"\n'),
        ('void sonic_step(struct task *task)\n',
         'extern int zstrip_supersonic_mode(void);\n'
         'extern void zlive_set_super_gold(int pulse);\n'
         'static unsigned char zsuper_on[2];\n'
         'static unsigned char zsuper_ring_tick[2];\n'
         'static unsigned char zsuper_phase;\n'
         'static struct character_constants zsuper_base_consts[2];\n'
         'static unsigned char zsuper_saved_consts[2];\n'
         'static void zsuper_disable(int p, struct player *rec, int restore_bgm) {\n'
         '    if (!zsuper_on[p]) return;\n'
         '    zsuper_on[p] = 0;\n'
         '    zsuper_ring_tick[p] = 0;\n'
         '    if (rec != NULL && zsuper_saved_consts[p]) {\n'
         '        rec->consts = zsuper_base_consts[p];\n'
         '    }\n'
         '    if (rec != NULL) rec->effects &= ~PLAYER_INVINCIBLE;\n'
         '    if (restore_bgm) (void)stream_restore_music();\n'
         '}\n'
         'static void zsuper_step_hook(struct task_work *work, struct task_motion *motion, struct player *record) {\n'
         '    int p = PLAYER_VARS(work)->player & 1;\n'
         '    int smode = zstrip_supersonic_mode();\n'
         '    if (smode <= 0 || demo_playing || IN_STAGE(STAGE_CHAOS7) || work->event->motions != NULL ||\n'
         '        work->mode == SONIC_DROWN || work->mode == SONIC_DOWN) {\n'
         '        if (zsuper_on[p]) zsuper_disable(p, record, !IN_STAGE(STAGE_CHAOS7));\n'
         '        return;\n'
         '    }\n'
         '    if (!zsuper_on[p]) {\n'
         '        int trigger = 0;\n'
         '        if (smode == 2 && work->mode >= SONIC_STAND) {\n'
         '            if (rings < 50) rings = 50;\n'
         '            trigger = 1;\n'
         '        } else if (smode == 1 && p == 0 && !(work->flags & PLAYER_ON_GROUND) && rings >= 50 &&\n'
         '                   PAD_BUTTONS(pad_records[0].press, pad_action_buttons)) {\n'
         '            trigger = 1;\n'
         '        }\n'
         '        if (trigger) {\n'
         '            if (!zsuper_saved_consts[p]) {\n'
         '                zsuper_base_consts[p] = record->consts;\n'
         '                zsuper_saved_consts[p] = 1;\n'
         '            }\n'
         '            zsuper_on[p] = 1;\n'
         '            zsuper_ring_tick[p] = 0;\n'
         '            record->consts.top_speed = zsuper_base_consts[p].top_speed * 1.45F;\n'
         '            record->consts.full_speed = zsuper_base_consts[p].full_speed * 1.45F;\n'
         '            record->consts.sprint_speed = zsuper_base_consts[p].sprint_speed * 1.35F;\n'
         '            record->consts.ground_accel = zsuper_base_consts[p].ground_accel * 1.45F;\n'
         '            record->consts.air_accel = zsuper_base_consts[p].air_accel * 1.45F;\n'
         '            record->consts.jump_speed = zsuper_base_consts[p].jump_speed * 1.18F;\n'
         '            if (smode == 1) {\n'
         '                motion->speed.y = 1.6F;\n'
         '                stream_request_music(MUSIC_SPRSONIC);\n'
         '            }\n'
         '            sound_play(SE_NOTICE, 0, 0, 0);\n'
         '        }\n'
         '    }\n'
         '    if (zsuper_on[p]) {\n'
         '        zsuper_phase = (unsigned char)((zsuper_phase + 3u) & 127u);\n'
         '        record->effects |= PLAYER_INVINCIBLE;\n'
         '        if (smode == 1) {\n'
         '            if (++zsuper_ring_tick[p] >= 60u) {\n'
         '                zsuper_ring_tick[p] = 0;\n'
         '                if (rings > 0) rings--;\n'
         '                if (rings <= 0) {\n'
         '                    zsuper_disable(p, record, 1);\n'
         '                }\n'
         '            }\n'
         '        }\n'
         '    }\n'
         '}\n'
         'void sonic_step(struct task *task)\n'),
        ('    if (edit_mode == 1) {\n'
         '        work->mode = SONIC_EDIT;\n'
         '    } else if (work->mode != SONIC_DOWN) {\n'
         '        sonic_choose_mode(work, motion, record);\n'
         '    }\n',
         '    if (edit_mode == 1) {\n'
         '        work->mode = SONIC_EDIT;\n'
         '    } else if (work->mode != SONIC_DOWN) {\n'
         '        sonic_choose_mode(work, motion, record);\n'
         '    }\n'
         '    if (work->mode != SONIC_INIT) {\n'
         '        zsuper_step_hook(work, motion, record);\n'
         '    }\n'),
        ('        task->destructor = sonic_destroy;\n'
         '        task->draw = sonic_draw;\n'
         '        break;\n',
         '        zsuper_on[PLAYER_VARS(work)->player & 1] = 0;\n'
         '        zsuper_saved_consts[PLAYER_VARS(work)->player & 1] = 0;\n'
         '        task->destructor = sonic_destroy;\n'
         '        task->draw = sonic_draw;\n'
         '        break;\n'),
        ('static void sonic_destroy(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '    struct task_motion *motion = task->motion;\n'
         '    struct player *record = motion->record;\n',
         'static void sonic_destroy(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '    struct task_motion *motion = task->motion;\n'
         '    struct player *record = motion->record;\n'
         '    zsuper_disable(PLAYER_VARS(work)->player & 1, record, 0);\n'),
        ('                draw_action(record->anim.actions[action].action,\n'
         '                            record->anim.frame);\n',
         '                if (zsuper_on[PLAYER_VARS(work)->player & 1]) {\n'
         '                    int ph = zsuper_phase < 64 ? zsuper_phase : (127 - zsuper_phase);\n'
         '                    zlive_set_super_gold(ph + 1);\n'
         '                }\n'
         '                draw_action(record->anim.actions[action].action,\n'
         '                            record->anim.frame);\n'
         '                zlive_set_super_gold(0);\n'),
        ('            if (work->flags & SONIC_CHARGED) {\n'
         '                aura_draw(work, motion, record);\n'
         '            }\n',
         '            if (work->flags & SONIC_CHARGED) {\n'
         '                aura_draw(work, motion, record);\n'
         '            } else if (zsuper_on[PLAYER_VARS(work)->player & 1] && FRAME_DRAWS() &&\n'
         '                       record->anim.state != PLAYER_ANIM_BLENDING) {\n'
         '                NJS_ARGB gcol;\n'
         '                int ph = zsuper_phase < 64 ? zsuper_phase : (127 - zsuper_phase);\n'
         '                gcol.a = 0.28F + (Float)ph * (0.14F / 64.0F);\n'
         '                gcol.r = 1.0F; gcol.g = 0.86F; gcol.b = 0.22F;\n'
         '                njPushMatrix(NULL);\n'
         '                njScale(NULL, 1.06F, 1.06F, 1.06F);\n'
         '                draw_attr_set(NJD_CONTROL_3D_CONSTANT_MATERIAL,\n'
         '                              NJD_FLAG_USE_ALPHA | NJD_FLAG_IGNORE_LIGHT);\n'
         '                njColorBlendingMode(NJD_DESTINATION_COLOR, NJD_COLOR_BLENDING_ONE);\n'
         '                njSetConstantMaterial(&gcol);\n'
         '                zlive_set_super_gold(ph + 1);\n'
         '                draw_action(record->anim.actions[action].action, record->anim.frame);\n'
         '                zlive_set_super_gold(0);\n'
         '                njColorBlendingMode(NJD_DESTINATION_COLOR, NJD_COLOR_BLENDING_INVSRCALPHA);\n'
         '                gcol.a = gcol.r = gcol.g = gcol.b = 0.0F;\n'
         '                njSetConstantMaterial(&gcol);\n'
         '                njPopMatrix(1);\n'
         '            }\n')],
    'modules/al_main/card.c': [
        ('static Uint8 card_work[BUM_WORK_SIZE(BUD_CAPACITY_1MB, CARD_DRIVES)];\n',
         'static Uint8 card_work[32]; /* zeebo: buInit ignora work (-488 KB bss) */\n')],
    'src/system/timer.c': [
        ('#ifdef NONMATCHING\n#define TSTR (*(volatile Uint8 *)0xffd80004)\n'
         '#define TCOR1 (*(volatile Uint32 *)0xffd80014)\n'
         '#define TCNT1 (*(volatile Uint32 *)0xffd80018)\n'
         '#define TCR1 (*(volatile Uint16 *)0xffd8001c)\n#else',
         '#ifdef NONMATCHING\n/* zeebo: sem TMU; o contador 1 vem de syTmrGetCount (zsys.c) */\n'
         'extern Uint8 ztmu_tstr;\nextern Uint32 ztmu_tcor1;\nextern Uint16 ztmu_tcr1;\n'
         'Uint32 ztmu_tcnt1(void);\n'
         '#define TSTR ztmu_tstr\n#define TCOR1 ztmu_tcor1\n'
         '#define TCNT1 (*ztmu_tcnt1_ref())\n#define TCR1 ztmu_tcr1\n'
         'Uint32 *ztmu_tcnt1_ref(void);\n#else')],
    'src/main.c': [
        # zprog_reset (zgame.c): os dados de um programa linkado voltam ao
        # estado inicial a cada leitura, como o binário relido do disco
        ('#include <ninja.h>\n',
         '#include <ninja.h>\n'
         'void zprog_reset(char *data, char *data_end, char *bss, char *bss_end);\n'
         '#define ZPROG_RESET(p) do { extern char p##_data_start[], p##_data_end[],'
         ' p##_bss_start[], p##_bss_end[]; zprog_reset(p##_data_start, p##_data_end,'
         ' p##_bss_start, p##_bss_end); } while (0)\n'),
        # ADVERTISE linkado no .mod (game.mk PROGRAMS): o binário SH-4 lido do
        # disco fica em MODULE_AREA, e a tabela de entrada ARM vai por cima
        ('        loader_read_prs("advertise.prs", ADVERTISE);\n',
         '        loader_read_prs("advertise.prs", ADVERTISE);\n'
         '        *ADVERTISE = advertise_entries;\n'
         '        ZPROG_RESET(advertise);\n'),
        # idem para SUMMARY (resumo da história e tutorial), nas três leituras
        ('        loader_read_prs("summary.prs", SUMMARY);\n',
         '        loader_read_prs("summary.prs", SUMMARY);\n'
         '        *SUMMARY = summary_entries;\n'
         '        ZPROG_RESET(summary);\n'),
        # T21: L+R+Cima por 3 s sai de qualquer modo ativo pelo caminho limpo de
        # reset do proprio jogo (stage_stop/stage_unload/RESET_RENDERER_AND_TEXTURES)
        ('        result = logo_step();\n',
         '        result = logo_step();\n'
         '        if (__builtin_expect(zdebug_menu_pending != 0, 0)) {\n'
         '            RESET_RENDERER_AND_TEXTURES();\n'
         '            game_mode = GAME_MODE_TITLE;\n'
         '            title_setup();\n'
         '            break;\n'
         '        }\n'),
        ('        result = title_step();\n',
         '        if (__builtin_expect(zdebug_menu_pending != 0, 0)) {\n'
         '            RESET_RENDERER_AND_TEXTURES();\n'
         '            title_setup();\n'
         '            break;\n'
         '        }\n'
         '        result = title_step();\n'),
        ('        result = ADVERTISE->step(&menu_entrance);\n',
         '        if (__builtin_expect(zdebug_menu_pending != 0, 0)) {\n'
         '            ADVERTISE->end(NULL);\n'
         '            RESET_RENDERER_AND_TEXTURES();\n'
         '            game_mode = GAME_MODE_TITLE;\n'
         '            title_setup();\n'
         '            break;\n'
         '        }\n'
         '        result = ADVERTISE->step(&menu_entrance);\n'),
        ('    fade_draw_cover();\n    play_time_count();\n',
         '    if (__builtin_expect(zdebug_menu_pending != 0, 0)) {\n'
         '        if (result == SELECT_STEP_RESET) {\n'
         '            RESET_RENDERER_AND_TEXTURES();\n'
         '            result = 0;\n'
         '            game_mode = GAME_MODE_TITLE;\n'
         '            title_setup();\n'
         '        } else if (game_mode == GAME_MODE_MENU) {\n'
         '            game_mode = GAME_MODE_TITLE;\n'
         '            title_setup();\n'
         '        }\n'
         '    }\n'
         '    fade_draw_cover();\n    play_time_count();\n')],
    'src/system/pad.c': [
        ('Bool pad_quit_pressed(int unused)\n{\n    return quit_pressed;\n}\n',
         'Bool pad_quit_pressed(int unused)\n{\n'
         '    extern int zdebug_menu_pending;\n'
         '    extern int game_mode;\n'
         '    if (__builtin_expect(zdebug_menu_pending != 0, 0) &&\n'
         '        game_mode >= 3 && game_mode != 10 && game_mode != 11) {\n'
         '        return 1;\n'
         '    }\n'
         '    return quit_pressed;\n}\n')],
    'src/object/placement.c': [
        ('        entry = placement->entry;\n'
         '        kind = &placement_list->kinds[entry->id & SET_KIND];\n',
         '        entry = placement->entry;\n'
         '        if (__builtin_expect(placement_list == NULL ||\n'
         '                             (entry->id & SET_KIND) >= placement_list->count, 0)) {\n'
         '            placement->flags &= ~PLACEMENT_ACTIVE;\n'
         '            continue;\n'
         '        }\n'
         '        kind = &placement_list->kinds[entry->id & SET_KIND];\n')],
    'sdk/ninja/njSystem.c': [
        ('    while (blanks == _nj_blank_count_) {\n    }\n',
         '    while (blanks == _nj_blank_count_) {\n        native_vsync();\n    }\n'),
        ('    while (!(SYNC_STATUS & SYNC_VERTICAL)) {\n    }\n    while (SYNC_STATUS & SYNC_VERTICAL) {\n    }\n',
         '    native_vsync();\n')],
    'sdk/ninja/njTexture.c': [
        ('    texmemlist = (NJS_TEXMEMLIST *)_nj_current_texlist->textures[n].texaddr;\n',
         '    if (_nj_current_texlist == NULL || _nj_current_texlist->textures == NULL ||\n'
         '        n >= _nj_current_texlist->nbTexture) {\n'
         '        return -1;\n'
         '    }\n'
         '    texmemlist = (NJS_TEXMEMLIST *)_nj_current_texlist->textures[n].texaddr;\n'
         '    if (texmemlist == NULL) {\n'
         '        return -1;\n'
         '    }\n')],
    'sdk/include/shinobi.h': [(
        '#define syCacheICI() ((void (*)(void))(0xa0000000 | (Uint32)syCacheICI_P2_))()',
        '#define syCacheICI() ((void)0)')],
    'engine/native/mesh.c': [
        ('#define P32 __ptr32 __uptr\n', '#define P32\n'),
        ('    if (last) {\n'
         '        last->next = &end_polygon;\n'
         '        mesh->last = last;\n'
         '    } else {\n'
         '        mesh->polygons = mesh->last = &end_polygon;\n'
         '    }\n'
         '}\n',
         '    if (last) {\n'
         '        last->next = &end_polygon;\n'
         '        mesh->last = last;\n'
         '    } else {\n'
         '        mesh->polygons = mesh->last = &end_polygon;\n'
         '    }\n'
         '}\n\n'
         '/* T20: polygon_find_floor e polygon_find_heights nativas em ARM C\n'
         ' * (elimina a emulacao de registradores SH-4 em f__polygon_find_floor/heights\n'
         ' * e corta ~90% dos poligonos no primeiro eixo x*x > reach). */\n'
         'float zmath_rsqrtf_fast(float x);\n'
         'float native_atan2(float y, float x);\n'
         'int32_t angle_arc_tan2(float y, float x);\n'
         'int32_t angle_arc_sin(float s);\n'
         'extern int32_t demo_playing;\n\n'
         'struct zmesh_surface {\n'
         '    int32_t found;\n'
         '    int32_t flags;\n'
         '    int32_t ang_x;\n'
         '    int32_t ang_z;\n'
         '    float level;\n'
         '    vector normal;\n'
         '};\n\n'
         'struct zfloor_query {\n'
         '    vector pos;\n'
         '    struct zmesh_surface floor;\n'
         '};\n\n'
         'struct zheight_query {\n'
         '    vector pos;\n'
         '    struct zmesh_surface below;\n'
         '    struct zmesh_surface above;\n'
         '};\n\n'
         '#define ZMESH_MARGIN 900.0f\n'
         '#define ZMESH_ANG_RAD 10430.0f\n'
         '#define ZMESH_EDGE_Y2 0x1.a36e2ep-14f\n'
         '#define ZMESH_LEVEL_START 220.0f\n\n'
         'static inline int zmesh_inside(const struct polygon *poly, float x, float z)\n'
         '{\n'
         '    const vector *v = poly->vertex;\n'
         '    float s01 = (x - v[0].x) * (v[1].z - v[0].z) - (z - v[0].z) * (v[1].x - v[0].x);\n'
         '    float s12 = (x - v[1].x) * (v[2].z - v[1].z) - (z - v[1].z) * (v[2].x - v[1].x);\n'
         '    float s20;\n'
         '    if (!(s01 * s12 > 0.0f)) return 0;\n'
         '    s20 = (x - v[2].x) * (v[0].z - v[2].z) - (z - v[2].z) * (v[0].x - v[2].x);\n'
         '    return s12 * s20 > 0.0f;\n'
         '}\n\n'
         'static inline int zmesh_near(const struct polygon *poly, const vector *pos)\n'
         '{\n'
         '    float reach = poly->radius + ZMESH_MARGIN;\n'
         '    float x = poly->center.x - pos->x;\n'
         '    float y, z;\n'
         '    x = x * x;\n'
         '    if (x > reach) return 0;\n'
         '    y = poly->center.y - pos->y;\n'
         '    y = y * y + x;\n'
         '    if (y > reach) return 0;\n'
         '    z = poly->center.z - pos->z;\n'
         '    z = z * z + y;\n'
         '    return !(z > reach);\n'
         '}\n\n'
         'static inline void zmesh_take(struct zmesh_surface *surf, int32_t flags,\n'
         '                              float level, float nx, float ny, float nz)\n'
         '{\n'
         '    float inv = zmath_rsqrtf_fast(nx * nx + ny * ny + nz * nz);\n'
         '    float unx = nx * inv, uny = ny * inv, unz = nz * inv;\n'
         '    surf->found = 1;\n'
         '    surf->flags = flags;\n'
         '    surf->level = level;\n'
         '    surf->normal.x = unx;\n'
         '    surf->normal.y = uny;\n'
         '    surf->normal.z = unz;\n'
         '    surf->ang_z = (int32_t)(-(native_atan2(unx, uny) * ZMESH_ANG_RAD));\n'
         '    surf->ang_x = (int32_t)(asinf(unz) * ZMESH_ANG_RAD);\n'
         '}\n\n'
         'static inline void zmesh_test_floor(struct zfloor_query *q, const struct polygon *poly,\n'
         '                                    int32_t flags, int *found_out)\n'
         '{\n'
         '    const vector *v;\n'
         '    float ax, ay, az, bx, by, bz, nx, ny, nz, offset, level;\n'
         '    if (!zmesh_inside(poly, q->pos.x, q->pos.z)) return;\n'
         '    v = poly->vertex;\n'
         '    ax = v[1].x - v[0].x; ay = v[1].y - v[0].y; az = v[1].z - v[0].z;\n'
         '    bx = v[2].x - v[0].x; by = v[2].y - v[0].y; bz = v[2].z - v[0].z;\n'
         '    nx = ay * bz - az * by;\n'
         '    ny = az * bx - ax * bz;\n'
         '    if (!(ny * ny > ZMESH_EDGE_Y2)) return;\n'
         '    nz = ax * by - ay * bx;\n'
         '    offset = -(nx * v[0].x + ny * v[0].y + nz * v[0].z);\n'
         '    level = -(q->pos.x * nx + q->pos.z * nz + offset) / ny;\n'
         '    if (q->floor.found && !(q->floor.level - ny > __builtin_fabsf(level - ny))) return;\n'
         '    *found_out = 1;\n'
         '    zmesh_take(&q->floor, flags, level, nx, ny, nz);\n'
         '}\n\n'
         'static inline void zmesh_test_heights(struct zheight_query *q, const struct polygon *poly,\n'
         '                                      int32_t flags, int *found_out)\n'
         '{\n'
         '    const vector *v;\n'
         '    struct zmesh_surface *surf;\n'
         '    float ax, ay, az, bx, by, bz, nx, ny, nz, offset, level;\n'
         '    if (!zmesh_inside(poly, q->pos.x, q->pos.z)) return;\n'
         '    v = poly->vertex;\n'
         '    ax = v[1].x - v[0].x; ay = v[1].y - v[0].y; az = v[1].z - v[0].z;\n'
         '    bx = v[2].x - v[0].x; by = v[2].y - v[0].y; bz = v[2].z - v[0].z;\n'
         '    nx = ay * bz - az * by;\n'
         '    ny = az * bx - ax * bz;\n'
         '    if (!(ny * ny > ZMESH_EDGE_Y2)) return;\n'
         '    nz = ax * by - ay * bx;\n'
         '    offset = -(nx * v[0].x + ny * v[0].y + nz * v[0].z);\n'
         '    level = -(q->pos.x * nx + q->pos.z * nz + offset) / ny;\n'
         '    if (level > q->pos.y) {\n'
         '        surf = &q->above;\n'
         '        if (surf->found && level > surf->level) return;\n'
         '    } else {\n'
         '        surf = &q->below;\n'
         '        if (surf->found && !(level > surf->level)) return;\n'
         '    }\n'
         '    *found_out = 1;\n'
         '    zmesh_take(surf, flags, level, nx, ny, nz);\n'
         '}\n\n'
         'int32_t polygon_find_floor(struct zfloor_query *query, void *object, uint32_t unused)\n'
         '{\n'
         '    struct collision_mesh *mesh;\n'
         '    struct polygon *poly;\n'
         '    vector at;\n'
         '    float low, high, center;\n'
         '    int before, found = 0;\n'
         '    (void)unused;\n'
         '    query->floor.found = 0;\n'
         '    for (mesh = collision_mesh_list; mesh != NULL; mesh = mesh->next) {\n'
         '        if (mesh->object == object) break;\n'
         '    }\n'
         '    if (!mesh || !mesh->polygons || mesh->polygons == &end_polygon) return 0;\n'
         '    poly = mesh->polygons;\n'
         '    at = query->pos;\n'
         '    low = at.z - mesh->span;\n'
         '    high = at.z + mesh->span;\n'
         '    center = poly->center.z;\n'
         '    if (low > center) {\n'
         '        if (mesh->last && mesh->last != &end_polygon && !(mesh->last->center.z > high)) {\n'
         '            for (poly = mesh->last; poly != NULL && poly != &end_polygon; poly = poly->prev) {\n'
         '                if (low > poly->center.z) break;\n'
         '                if (zmesh_near(poly, &at)) zmesh_test_floor(query, poly, mesh->flags, &found);\n'
         '            }\n'
         '            return found;\n'
         '        }\n'
         '        do {\n'
         '            poly = poly->next;\n'
         '            if (!poly || poly == &end_polygon) return 0;\n'
         '            before = low > center;\n'
         '            center = poly->center.z;\n'
         '        } while (before);\n'
         '    }\n'
         '    for (; poly != NULL && poly != &end_polygon; poly = poly->next) {\n'
         '        if (!(high > poly->center.z)) break;\n'
         '        if (zmesh_near(poly, &at)) zmesh_test_floor(query, poly, mesh->flags, &found);\n'
         '    }\n'
         '    return found;\n'
         '}\n\n'
         'int32_t polygon_find_heights(struct zheight_query *query, void *object, uint32_t unused)\n'
         '{\n'
         '    struct collision_mesh *mesh;\n'
         '    struct polygon *poly;\n'
         '    vector at;\n'
         '    float low, high;\n'
         '    int found = 0;\n'
         '    (void)unused;\n'
         '    for (mesh = collision_mesh_list; mesh != NULL; mesh = mesh->next) {\n'
         '        if (mesh->object == object) break;\n'
         '    }\n'
         '    if (!mesh) {\n'
         '        query->below.found = 0;\n'
         '        query->above.found = 0;\n'
         '        return 0;\n'
         '    }\n'
         '    query->below.found = 0;\n'
         '    query->above.found = 0;\n'
         '    at = query->pos;\n'
         '    query->below.level = -ZMESH_LEVEL_START + at.y;\n'
         '    query->above.level = ZMESH_LEVEL_START + at.y;\n'
         '    poly = mesh->polygons;\n'
         '    if (!poly || poly == &end_polygon) return 0;\n'
         '    low = at.z - mesh->span;\n'
         '    high = at.z + mesh->span;\n'
         '    if (low > poly->center.z) {\n'
         '        if (mesh->last && mesh->last != &end_polygon && !(mesh->last->center.z > high)) {\n'
         '            for (poly = mesh->last; poly != NULL && poly != &end_polygon; poly = poly->prev) {\n'
         '                if (low > poly->center.z) break;\n'
         '                if (zmesh_near(poly, &at)) zmesh_test_heights(query, poly, mesh->flags, &found);\n'
         '            }\n'
         '            return found;\n'
         '        }\n'
         '        do {\n'
         '            poly = poly->next;\n'
         '        } while (poly && poly != &end_polygon && low > poly->center.z);\n'
         '    }\n'
         '    for (; poly != NULL && poly != &end_polygon; poly = poly->next) {\n'
         '        if (!(high > poly->center.z)) break;\n'
         '        if (zmesh_near(poly, &at)) zmesh_test_heights(query, poly, mesh->flags, &found);\n'
         '    }\n'
         '    return found;\n'
         '}\n')],
    'src/collision/polygon.c': [
        ('        pos.x = ball->pos.x - x0;\n'
         '        pos.y = ball->pos.y - y0;\n'
         '        pos.z = ball->pos.z - z0;\n'
         '        speed = ball->speed;\n'
         '        njPushMatrix(&_unit_matrix_);\n'
         '        /* @hack type: each point\'s x converted back to its NJS_POINT3, as in\n'
         '         * sweep_model; as (const char *)&tri[0] and so on, 227 of 1121 words\n'
         '         * differ */\n'
         '        triangle_normal((const char *)(NJS_POINT3 *)&tri[0].x,\n'
         '                        (const char *)(NJS_POINT3 *)&tri[1].x,\n'
         '                        (const char *)(NJS_POINT3 *)&tri[2].x, &normal);\n'
         '        /* @hack redundant: the unit normal in a loop of one pass, which has\n'
         '         * SHC load ANGLE_PER_RADIAN into FR14, njCalcPoint\'s address into R11\n'
         '         * and 0.0F into FR15 only once the loop over near has passed its\n'
         '         * first test (0x8c02a60a to 0x8c02a614); without it, 40 of 1121\n'
         '         * words differ */\n'
         '        do {\n'
         '            UNIT_NORMAL(&normal);\n'
         '        } while (0);\n',
         '        pos.x = ball->pos.x - x0;\n'
         '        pos.y = ball->pos.y - y0;\n'
         '        pos.z = ball->pos.z - z0;\n'
         '        speed = ball->speed;\n'
         '        triangle_normal((const char *)(NJS_POINT3 *)&tri[0].x,\n'
         '                        (const char *)(NJS_POINT3 *)&tri[1].x,\n'
         '                        (const char *)(NJS_POINT3 *)&tri[2].x, &normal);\n'
         '        if (njUnitVector(&normal) == 0.0F) {\n'
         '            normal.x = 0.0F;\n'
         '            normal.y = 1.0F;\n'
         '            normal.z = 0.0F;\n'
         '        }\n'
         '        {\n'
         '            Float zd0 = pos.x * normal.x + pos.y * normal.y + pos.z * normal.z;\n'
         '            Float zd1 = zd0 + speed.x * normal.x + speed.y * normal.y + speed.z * normal.z;\n'
         '            Float zlim = ball->radius + 0.5F;\n'
         '            if ((zd0 > zlim && zd1 > zlim) || (zd0 < -zlim && zd1 < -zlim)) {\n'
         '                continue;\n'
         '            }\n'
         '        }\n'
         '        njPushMatrix(&_unit_matrix_);\n')],
    'sdk/ninja/njMotSrc.c': [
        ('#include <sg_xpt.h>\n',
         '#include <sg_xpt.h>\n#include "zmotion.h"\n'),
        ('    t = _nj_motion_data_info_.frame - (Float)(Sint32)key->keyframe;\n'
         '    span = (Sint32)next->keyframe - (Sint32)key->keyframe;\n'
         '    if (span > 0) {\n'
         '        inverse = (Float)span;\n'
         '        inverse = _builtin_fsrra(inverse);\n'
         '        inverse *= inverse;\n'
         '        t *= inverse;\n'
         '    }\n'
         '    rest = 1.0F;\n',
         '    (void)inverse;\n'
         '    span = (Sint32)next->keyframe - (Sint32)key->keyframe;\n'
         '    if (__builtin_expect(!zmot_exact() && zstrip_anim_mode() >= 2, 0)) {\n'
         '        out[0] = key->key[0]; out[1] = key->key[1]; out[2] = key->key[2];\n'
         '        return;\n'
         '    }\n'
         '    t = zmot_calc_t_float(_nj_motion_data_info_.frame, (Sint32)key->keyframe, span);\n'
         '    rest = 1.0F;\n'),
        ('    t = _nj_motion_data_info_.frame - (Float)(Sint32)key->keyframe;\n'
         '    span = (Sint32)next->keyframe - (Sint32)key->keyframe;\n'
         '    if (span > 0) {\n'
         '        inverse = (Float)span;\n'
         '        inverse = _builtin_fsrra(inverse);\n'
         '        inverse *= inverse;\n'
         '        t *= inverse;\n'
         '    }\n'
         '    rest = 1.0F - t;\n'
         '    out[0] = (Angle)(((Float)key->key[0] * rest) + ((Float)next->key[0] * t));\n'
         '    out[1] = (Angle)(((Float)key->key[1] * rest) + ((Float)next->key[1] * t));\n'
         '    out[2] = (Angle)(((Float)key->key[2] * rest) + ((Float)next->key[2] * t));\n',
         '    (void)t; (void)rest; (void)inverse;\n'
         '    span = (Sint32)next->keyframe - (Sint32)key->keyframe;\n'
         '    {\n'
         '        int tq = zmot_calc_t_q16(_nj_motion_data_info_.frame, (Sint32)key->keyframe, span);\n'
         '        out[0] = (Angle)zmot_lerp_i32(key->key[0], next->key[0], tq);\n'
         '        out[1] = (Angle)zmot_lerp_i32(key->key[1], next->key[1], tq);\n'
         '        out[2] = (Angle)zmot_lerp_i32(key->key[2], next->key[2], tq);\n'
         '    }\n'),
        ('static void cubic_vector(NJS_MKEY_F *keys, Uint32 index, Uint32 count,\n'
         '                         Float *out)\n'
         '{\n',
         'static void cubic_vector(NJS_MKEY_F *keys, Uint32 index, Uint32 count,\n'
         '                         Float *out)\n'
         '{\n'
         '    if (__builtin_expect(!zmot_exact() && zstrip_anim_mode() >= 1, 0)) {\n'
         '        linear_vector(keys, index, count, out);\n'
         '        return;\n'
         '    }\n'),
        ('static void cubic_angles(NJS_MKEY_A *keys, Uint32 index, Uint32 count,\n'
         '                         Angle *out)\n'
         '{\n',
         'static void cubic_angles(NJS_MKEY_A *keys, Uint32 index, Uint32 count,\n'
         '                         Angle *out)\n'
         '{\n'
         '    if (__builtin_expect(!zmot_exact() && zstrip_anim_mode() >= 1, 0)) {\n'
         '        linear_angles(keys, index, count, out);\n'
         '        return;\n'
         '    }\n'),
        ('    t = _nj_shape_data_info_.frame - (Float)(Sint32)key->keyframe;\n'
         '    span = (Sint32)next->keyframe - (Sint32)key->keyframe;\n'
         '    if (span > 0) {\n'
         '        inverse = (Float)span;\n'
         '        inverse = _builtin_fsrra(inverse);\n'
         '        inverse *= inverse;\n'
         '        t *= inverse;\n'
         '    }\n',
         '    (void)inverse;\n'
         '    span = (Sint32)next->keyframe - (Sint32)key->keyframe;\n'
         '    t = zmot_calc_t_float(_nj_shape_data_info_.frame, (Sint32)key->keyframe, span);\n'),
        ('static void draw_cubic_shape(NJS_OBJECT *obj)\n'
         '{\n',
         'static void draw_linear_shape(NJS_OBJECT *obj);\n'
         'static void draw_cubic_shape(NJS_OBJECT *obj)\n'
         '{\n'
         '    if (__builtin_expect(!zmot_exact() && zstrip_anim_mode() >= 1, 0)) {\n'
         '        draw_linear_shape(obj);\n'
         '        return;\n'
         '    }\n'),
        ('    out[0] = (Angle)(((Float)key->key[0] * rest) + ((Float)x * t));\n'
         '    out[1] = (Angle)(((Float)key->key[1] * rest) + ((Float)y * t));\n'
         '    out[2] = (Angle)(((Float)key->key[2] * rest) + ((Float)z * t));\n',
         '    (void)t; (void)rest; (void)inverse;\n'
         '    {\n'
         '        int tq = zmot_calc_t_q16(_nj_motion_data_info_.frame, (Sint32)key->keyframe, span);\n'
         '        out[0] = (Angle)zmot_lerp_i32(key->key[0], x, tq);\n'
         '        out[1] = (Angle)zmot_lerp_i32(key->key[1], y, tq);\n'
         '        out[2] = (Angle)zmot_lerp_i32(key->key[2], z, tq);\n'
         '    }\n'),
    ],
    'sdk/ninja/njMotLinkSrc.c': [
        ('#include <sg_xpt.h>\n',
         '#include <sg_xpt.h>\n#include "zmotion.h"\n'),
        ('    t = _nj_motlink_data_info_[_nj_mot_current_data_].frame -\n'
         '        (Float)(*(const Sint32 *)&key->keyframe);\n'
         '    span = keys->keyframe - key->keyframe;\n'
         '    if (span > 0) {\n'
         '        inverse = (Float)span;\n'
         '        inverse = _builtin_fsrra(inverse);\n'
         '        inverse *= inverse;\n'
         '        t *= inverse;\n'
         '    }\n'
         '    rest = 1.0F;\n',
         '    (void)inverse;\n'
         '    span = keys->keyframe - key->keyframe;\n'
         '    t = zmot_calc_t_float(_nj_motlink_data_info_[_nj_mot_current_data_].frame, (Sint32)key->keyframe, span);\n'
         '    rest = 1.0F;\n'),
        ('    t = _nj_motlink_data_info_[_nj_mot_current_data_].frame -\n'
         '        (Float)(*(const Sint32 *)&key->keyframe);\n'
         '    span = keys->keyframe - key->keyframe;\n'
         '    if (span > 0) {\n'
         '        inverse = (Float)span;\n'
         '        inverse = _builtin_fsrra(inverse);\n'
         '        inverse *= inverse;\n'
         '        t *= inverse;\n'
         '    }\n'
         '    rest = 1.0F - t;\n'
         '    out[0] = (Angle)(((Float)key->key[0] * rest) + ((Float)keys->key[0] * t));\n'
         '    out[1] = (Angle)(((Float)key->key[1] * rest) + ((Float)keys->key[1] * t));\n'
         '    out[2] = (Angle)(((Float)key->key[2] * rest) + ((Float)keys->key[2] * t));\n',
         '    (void)t; (void)rest; (void)inverse;\n'
         '    span = keys->keyframe - key->keyframe;\n'
         '    {\n'
         '        int tq = zmot_calc_t_q16(_nj_motlink_data_info_[_nj_mot_current_data_].frame, (Sint32)key->keyframe, span);\n'
         '        out[0] = (Angle)zmot_lerp_i32(key->key[0], keys->key[0], tq);\n'
         '        out[1] = (Angle)zmot_lerp_i32(key->key[1], keys->key[1], tq);\n'
         '        out[2] = (Angle)zmot_lerp_i32(key->key[2], keys->key[2], tq);\n'
         '    }\n'),
    ],
    'src/draw/pose.c': [
        ('#include <sg_xpt.h>\n',
         '#include <sg_xpt.h>\n#include "zmotion.h"\n'),
        ('            if (key->keyframe == walk->frames - 1) {\n'
         '                next = mdata->p[i];\n'
         '                rate = walk->frame - key->keyframe;\n'
         '            } else {\n'
         '                rate = (walk->frame - key->keyframe) /\n'
         '                       (Float)(next->keyframe - key->keyframe);\n'
         '            }\n',
         '            if (key->keyframe == walk->frames - 1) {\n'
         '                next = mdata->p[i];\n'
         '                rate = zmot_exact() ? walk->frame - key->keyframe\n'
         '                                    : zmot_calc_t_float(walk->frame, (Sint32)key->keyframe, 1);\n'
         '            } else {\n'
         '                rate = zmot_exact() ? (walk->frame - key->keyframe) /\n'
         '                                      (Float)(next->keyframe - key->keyframe)\n'
         '                                    : zmot_calc_t_float(walk->frame, (Sint32)key->keyframe,\n'
         '                                         (Sint32)(next->keyframe - key->keyframe));\n'
         '            }\n'),
        ('                ax = x + (Angle)(dx * rate);\n'
         '                ay = y + (Angle)(dy * rate);\n'
         '                az = z + (Angle)(dz * rate);\n',
         '                if (zmot_exact()) {\n'
         '                    ax = x + (Angle)(dx * rate);\n'
         '                    ay = y + (Angle)(dy * rate);\n'
         '                    az = z + (Angle)(dz * rate);\n'
         '                } else {\n'
         '                    int tq = zmot_float_to_q16(rate);\n'
         '                    ax = x + (Angle)(((long long)dx * tq) >> 16);\n'
         '                    ay = y + (Angle)(((long long)dy * tq) >> 16);\n'
         '                    az = z + (Angle)(((long long)dz * tq) >> 16);\n'
         '                }\n'),
    ],
    'src/draw/tree.c': [
        ('#include "draw/model.h"\n#include "draw/tree.h"\n',
         '#include "draw/model.h"\n#include "draw/tree.h"\n'
         '#include "system/frame.h"\n#include "system/port.h"\n'),
        ('void draw_tree(NJS_OBJECT *object)\n{\n    njGetkmPointer();\n',
         'void draw_tree(NJS_OBJECT *object)\n{\n'
         '    if (!FRAME_DRAWS() || event_skipping) {\n        return;\n    }\n'
         '    njGetkmPointer();\n'),
    ],
    'src/draw/action.c': [
        ('#include <sg_xpt.h>\n',
         '#include <sg_xpt.h>\n#include "zmotion.h"\n#include "system/frame.h"\n#include "system/port.h"\n'),
        ('    weight =\n'
         '        _nj_motion_data_info_.frame - (Float)(*(const Sint32 *)&key->keyframe);\n'
         '    span = next->keyframe - key->keyframe;\n'
         '    if (span > 0) {\n'
         '        /* inverse becomes 1 / span, to FSRRA\'s precision, as the square of\n'
         '         * its 1 / sqrt(span) */\n'
         '        inverse = (Float)span;\n'
         '        inverse = _builtin_fsrra(inverse);\n'
         '        inverse *= inverse;\n'
         '        weight *= inverse;\n'
         '    }\n',
         '    (void)inverse;\n'
         '    span = next->keyframe - key->keyframe;\n'
         '    weight = zmot_calc_t_float(_nj_motion_data_info_.frame, (Sint32)key->keyframe, span);\n'),
        ('    weight =\n'
         '        _nj_motion_data_info_.frame - (Float)(*(const Sint32 *)&key->keyframe);\n'
         '    span = next->keyframe - key->keyframe;\n'
         '    if (span > 0) {\n'
         '        inverse = (Float)span;\n'
         '        inverse = _builtin_fsrra(inverse);\n'
         '        inverse *= inverse;\n'
         '        weight *= inverse;\n'
         '    }\n'
         '    rest = 1.0F - weight;\n'
         '    out[0] =\n'
         '        (Angle)(((Float)key->key[0] * rest) + ((Float)next->key[0] * weight));\n'
         '    out[1] =\n'
         '        (Angle)(((Float)key->key[1] * rest) + ((Float)next->key[1] * weight));\n'
         '    out[2] =\n'
         '        (Angle)(((Float)key->key[2] * rest) + ((Float)next->key[2] * weight));\n',
         '    (void)weight; (void)rest; (void)inverse;\n'
         '    span = next->keyframe - key->keyframe;\n'
         '    {\n'
         '        int tq = zmot_calc_t_q16(_nj_motion_data_info_.frame, (Sint32)key->keyframe, span);\n'
         '        out[0] = (Angle)zmot_lerp_i32(key->key[0], next->key[0], tq);\n'
         '        out[1] = (Angle)zmot_lerp_i32(key->key[1], next->key[1], tq);\n'
         '        out[2] = (Angle)zmot_lerp_i32(key->key[2], next->key[2], tq);\n'
         '    }\n'),
        ('    weight =\n'
         '        _nj_shape_data_info_.frame - (Float)(*(const Sint32 *)&key->keyframe);\n'
         '    span = next->keyframe - key->keyframe;\n'
         '    if (span > 0) {\n'
         '        inverse = (Float)span;\n'
         '        inverse = _builtin_fsrra(inverse);\n'
         '        inverse *= inverse;\n'
         '        weight *= inverse;\n'
         '    }\n',
         '    (void)inverse;\n'
         '    span = next->keyframe - key->keyframe;\n'
         '    weight = zmot_calc_t_float(_nj_shape_data_info_.frame, (Sint32)key->keyframe, span);\n'),
        ('void draw_action(NJS_ACTION *action, Float frame)\n'
         '{\n'
         '    NJS_MOTION *motion = action->motion;\n'
         '    NJS_OBJECT *object = action->object;\n'
         '\n'
         '    if (action_start_motion(motion, frame) == 0) {\n'
         '        action_select_steps(object);\n'
         '        njGetkmPointer();\n'
         '        action_draw_motion_tree(object);\n'
         '        njSetkmPointer();\n'
         '    }\n'
         '}\n'
         '\n'
         'void draw_motion(NJS_OBJECT *object, NJS_MOTION *motion, Float frame)\n'
         '{\n'
         '    if (action_start_motion(motion, frame) == 0) {\n'
         '        action_select_steps(object);\n'
         '        njGetkmPointer();\n'
         '        action_draw_motion_tree(object);\n'
         '        njSetkmPointer();\n'
         '    }\n'
         '}\n',
         'void draw_action(NJS_ACTION *action, Float frame)\n'
         '{\n'
         '    NJS_MOTION *motion = action->motion;\n'
         '    NJS_OBJECT *object = action->object;\n'
         '    int step_far = 0;\n'
         '\n'
         '    if (_nj_motion_callback_ == NULL && (!FRAME_DRAWS() || event_skipping)) {\n'
         '        return;\n'
         '    }\n'
         '    if (!zlive_hierarchy_in_view(object, motion, 140.0F, &step_far)) {\n'
         '        return;\n'
         '    }\n'
         '    if (action_start_motion(motion, frame) == 0) {\n'
         '        int prev_far = zmot_step_far;\n'
         '        zmot_step_far = step_far;\n'
         '        action_select_steps(object);\n'
         '        njGetkmPointer();\n'
         '        action_draw_motion_tree(object);\n'
         '        njSetkmPointer();\n'
         '        zmot_step_far = prev_far;\n'
         '    }\n'
         '}\n'
         '\n'
         'void draw_motion(NJS_OBJECT *object, NJS_MOTION *motion, Float frame)\n'
         '{\n'
         '    int step_far = 0;\n'
         '\n'
         '    if (_nj_motion_callback_ == NULL && (!FRAME_DRAWS() || event_skipping)) {\n'
         '        return;\n'
         '    }\n'
         '    if (!zlive_hierarchy_in_view(object, motion, 140.0F, &step_far)) {\n'
         '        return;\n'
         '    }\n'
         '    if (action_start_motion(motion, frame) == 0) {\n'
         '        int prev_far = zmot_step_far;\n'
         '        zmot_step_far = step_far;\n'
         '        action_select_steps(object);\n'
         '        njGetkmPointer();\n'
         '        action_draw_motion_tree(object);\n'
         '        njSetkmPointer();\n'
         '        zmot_step_far = prev_far;\n'
         '    }\n'
         '}\n'),
    ],
    'src/draw/action_link.c': [
        ('#include <sg_xpt.h>\n',
         '#include <sg_xpt.h>\n#include "zmotion.h"\n#include "system/frame.h"\n#include "system/port.h"\n'),
        ('    weight = _nj_motlink_data_info_[_nj_mot_current_data_].frame -\n'
         '             (Float)(Sint32)key->keyframe;\n'
         '    span = (Sint32)keys->keyframe - (Sint32)key->keyframe;\n'
         '    if (span > 0) {\n'
         '        /* inverse becomes 1 / span, to FSRRA\'s precision, as the square of\n'
         '         * its 1 / sqrt(span) */\n'
         '        inverse = (Float)span;\n'
         '        inverse = _builtin_fsrra(inverse);\n'
         '        inverse *= inverse;\n'
         '        weight *= inverse;\n'
         '    }\n',
         '    (void)inverse;\n'
         '    span = (Sint32)keys->keyframe - (Sint32)key->keyframe;\n'
         '    weight = zmot_calc_t_float(_nj_motlink_data_info_[_nj_mot_current_data_].frame, (Sint32)key->keyframe, span);\n'),
        ('    weight = _nj_motlink_data_info_[_nj_mot_current_data_].frame -\n'
         '             (Float)(Sint32)key->keyframe;\n'
         '    span = (Sint32)keys->keyframe - (Sint32)key->keyframe;\n'
         '    if (span > 0) {\n'
         '        inverse = (Float)span;\n'
         '        inverse = _builtin_fsrra(inverse);\n'
         '        inverse *= inverse;\n'
         '        weight *= inverse;\n'
         '    }\n'
         '    rest = 1.0F - weight;\n'
         '    out[0] =\n'
         '        (Angle)(((Float)key->key[0] * rest) + ((Float)keys->key[0] * weight));\n'
         '    out[1] =\n'
         '        (Angle)(((Float)key->key[1] * rest) + ((Float)keys->key[1] * weight));\n'
         '    out[2] =\n'
         '        (Angle)(((Float)key->key[2] * rest) + ((Float)keys->key[2] * weight));\n',
         '    (void)weight; (void)rest; (void)inverse;\n'
         '    span = (Sint32)keys->keyframe - (Sint32)key->keyframe;\n'
         '    {\n'
         '        int tq = zmot_calc_t_q16(_nj_motlink_data_info_[_nj_mot_current_data_].frame, (Sint32)key->keyframe, span);\n'
         '        out[0] = (Angle)zmot_lerp_i32(key->key[0], keys->key[0], tq);\n'
         '        out[1] = (Angle)zmot_lerp_i32(key->key[1], keys->key[1], tq);\n'
         '        out[2] = (Angle)zmot_lerp_i32(key->key[2], keys->key[2], tq);\n'
         '    }\n'),
        ('    motions = link->motionlink;\n'
         '    object = link->object;\n',
         '    motions = link->motionlink;\n'
         '    object = link->object;\n'
         '    if (_nj_motion_callback_ == NULL && (!FRAME_DRAWS() || event_skipping)) {\n'
         '        return;\n'
         '    }\n'
         '    {\n'
         '        int step_far = 0;\n'
         '        if (motions && !zlive_hierarchy_in_view(object, motions->motion[0], 140.0F, &step_far)) {\n'
         '            return;\n'
         '        }\n'
         '    }\n'),
    ],
    'modules/stg01/plants.c': [
        ('#include "system/util.h"\n',
         '#include "system/util.h"\n#include "system/frame.h"\n#include "system/port.h"\n#include "zfeat.h"\n'
         'extern int zlive_point_in_view(float x, float y, float z, float r);\n'),
        ('void beach_butterfly_step(struct task *task)\n{\n    struct task_work *work = task->work;\n',
         'void beach_butterfly_step(struct task *task)\n{\n    struct task_work *work = task->work;\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FLORA_FAUNA) >= 1, 0)) {\n'
         '        if (zfeat_mode(ZFEAT_FLORA_FAUNA) >= 2) return;\n'
         '        if ((zfeat_frame_seq & 1u) != 0u) return;\n'
         '    }\n'),
        ('static void beach_bkusa_draw(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '    Angle ang;\n'
         '\n'
         '    texture_set_stage();\n',
         'static void beach_bkusa_draw(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '    Angle ang;\n'
         '\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FLORA_FAUNA) >= 2, 0) ||\n'
         '        !FRAME_DRAWS() || !zlive_point_in_view(work->pos.x, work->pos.y, work->pos.z, 65.0F)) {\n'
         '        return;\n'
         '    }\n'
         '    texture_set_stage();\n'),
        ('    NJS_VECTOR unused;\n'
         '    Angle ang;\n'
         '\n'
         '    texture_set_stage();\n',
         '    NJS_VECTOR unused;\n'
         '    Angle ang;\n'
         '\n'
         '    (void)unused;\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FLORA_FAUNA) >= 2, 0) ||\n'
         '        !FRAME_DRAWS() || !zlive_point_in_view(work->pos.x, work->pos.y, work->pos.z, 65.0F)) {\n'
         '        return;\n'
         '    }\n'
         '    texture_set_stage();\n'),
        ('    draw_tree(&beach_mkusa_leaf_1_object);\n'
         '    draw_tree(&beach_mkusa_leaf_2_object);\n'
         '    draw_tree(&beach_mkusa_leaf_3_object);\n'
         '    draw_tree(&beach_mkusa_leaf_4_object);\n'
         '    draw_tree(&beach_mkusa_leaf_5_object);\n'
         '    draw_tree(&beach_mkusa_leaf_6_object);\n'
         '    draw_tree(&beach_mkusa_leaf_7_object);\n'
         '    draw_tree(&beach_mkusa_leaf_8_object);\n',
         '    draw_tree(&beach_mkusa_leaf_1_object);\n'),
    ],
    'modules/stg04/police.c': [
        ('#include "system/util.h"\n',
         '#include "system/util.h"\n#include "progress/demo.h"\n#include "system/port.h"\n'
         'extern int zlive_point_in_view(float x, float y, float z, float r);\n'),
        ('    if (frame_step) {\n'
         '        return;\n'
         '    }\n',
         '    if (frame_step || (!demo_playing && POLICE_GLOW(record) <= 0.01F)) {\n'
         '        return;\n'
         '    }\n'),
        ('    njFogDisable();\n'
         '    njDrawSprite3D(&police_glow, 0, NJD_SPRITE_ALPHA | NJD_SPRITE_COLOR);\n'
         '    njFogEnable();\n'
         '    njPopMatrix(1);\n',
         '    njFogDisable();\n'
         '    njDrawSprite3D(&police_glow, 0, NJD_SPRITE_ALPHA | NJD_SPRITE_COLOR);\n'
         '    njFogEnable();\n'
         '    njPopMatrix(1);\n'
         '    if (!demo_playing && camera_work != NULL) {\n'
         '        Float cdx = work->pos.x - camera_work->pos.x;\n'
         '        Float cdz = work->pos.z - camera_work->pos.z;\n'
         '        if (cdx * cdx + cdz * cdz > 220.0F * 220.0F) {\n'
         '            draw_set_material(0.0F, 0.0F, 0.0F, 0.0F);\n'
         '            njColorBlendingMode(NJD_SOURCE_COLOR, NJD_COLOR_BLENDING_SRCALPHA);\n'
         '            njColorBlendingMode(NJD_DESTINATION_COLOR, NJD_COLOR_BLENDING_INVSRCALPHA);\n'
         '            return;\n'
         '        }\n'
         '    }\n'),
        ('    if (!draw_in_view(work->pos.x, work->pos.y, work->pos.z, 50.0F)) {\n'
         '        return;\n'
         '    }\n'
         '    enemy_spring_scale(work, record);\n'
         '    draw_set_material(0.0F, 0.0F, 0.0F, 0.0F);\n',
         '    if (!zlive_point_in_view(work->pos.x, work->pos.y, work->pos.z, 50.0F) ||\n'
         '        !draw_in_view(work->pos.x, work->pos.y, work->pos.z, 50.0F)) {\n'
         '        return;\n'
         '    }\n'
         '    enemy_spring_scale(work, record);\n'
         '    if (!FRAME_DRAWS()) {\n'
         '        action = &police_action;\n'
         '        if (record->frame >= action->motion->nbFrame) {\n'
         '            record->frame -= action->motion->nbFrame;\n'
         '        }\n'
         '        return;\n'
         '    }\n'
         '    draw_set_material(0.0F, 0.0F, 0.0F, 0.0F);\n'),
        ('    enemy_collide(work, record);\n',
         '    if (demo_playing) {\n'
         '        enemy_collide(work, record);\n'
         '    } else {\n'
         '        int ph = (int)work->timer + ((int)(unsigned long)work >> 6);\n'
         '        int need_col = 1;\n'
         '        if (work->mode == POLICE_WAIT && record->motion.speed.x == 0.0F && record->motion.speed.z == 0.0F) {\n'
         '            need_col = ((ph & 15) == 0);\n'
         '        } else if (player_work[0] != NULL) {\n'
         '            Float pdx = work->pos.x - player_work[0]->pos.x;\n'
         '            Float pdz = work->pos.z - player_work[0]->pos.z;\n'
         '            if (pdx > 180.0F || pdx < -180.0F || pdz > 180.0F || pdz < -180.0F) {\n'
         '                need_col = ((ph & 1) == 0);\n'
         '            }\n'
         '        }\n'
         '        if (need_col) {\n'
         '            enemy_collide(work, record);\n'
         '        }\n'
         '    }\n'),
        ('    if (work->flags & POLICE_SOLID) {\n'
         '        collision_register(work);\n'
         '    }\n',
         '    if (work->flags & POLICE_SOLID) {\n'
         '        int reg = 1;\n'
         '        if (!demo_playing && work->mode == POLICE_WAIT && player_work[0] != NULL) {\n'
         '            Float pdx = work->pos.x - player_work[0]->pos.x;\n'
         '            Float pdz = work->pos.z - player_work[0]->pos.z;\n'
         '            if (pdx > 240.0F || pdx < -240.0F || pdz > 240.0F || pdz < -240.0F) {\n'
         '                reg = 0;\n'
         '            }\n'
         '        }\n'
         '        if (reg) {\n'
         '            collision_register(work);\n'
         '        }\n'
         '    }\n'),
    ],
    'modules/stg04/searchlight.c': [
        ('#include "system/util.h"\n',
         '#include "system/util.h"\n#include "player/player.h"\n#include "progress/demo.h"\n'
         '#include "system/frame.h"\n#include "system/port.h"\n'
         'extern int zlive_point_in_view(float x, float y, float z, float r);\n'),
        ('        if (!placement_editing(task)) {\n'
         '            collision_register(work);\n'
         '            object_clear_touch(work, NULL);\n'
         '        }\n',
         '        if (!placement_editing(task)) {\n'
         '            int near_p = 1;\n'
         '            if (!demo_playing && player_work[0] != NULL) {\n'
         '                Float dx = work->pos.x - player_work[0]->pos.x;\n'
         '                Float dz = work->pos.z - player_work[0]->pos.z;\n'
         '                if (dx > 140.0F || dx < -140.0F || dz > 140.0F || dz < -140.0F) {\n'
         '                    near_p = 0;\n'
         '                }\n'
         '            }\n'
         '            if (near_p) {\n'
         '                collision_register(work);\n'
         '                object_clear_touch(work, NULL);\n'
         '            }\n'
         '        }\n'),
        ('    texture_set_stage();\n'
         '    njPushMatrix(NULL);\n',
         '    if (!FRAME_DRAWS() || !zlive_point_in_view(work->pos.x, work->pos.y, work->pos.z, 180.0F)) {\n'
         '        return;\n'
         '    }\n'
         '    texture_set_stage();\n'
         '    njPushMatrix(NULL);\n'),
    ],
    'modules/stg04/group.c': [
        ('#include "system/util.h"\n',
         '#include "system/util.h"\n#include "progress/demo.h"\n#include "system/frame.h"\n#include "system/port.h"\n'
         'extern int zlive_point_in_view(float x, float y, float z, float r);\n'),
        ('static void group_raft_draw(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '\n'
         '    texture_set_stage();\n',
         'static void group_raft_draw(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '\n'
         '    if (!FRAME_DRAWS() || !zlive_point_in_view(work->pos.x, work->pos.y, work->pos.z, 90.0F)) {\n'
         '        return;\n'
         '    }\n'
         '    texture_set_stage();\n'),
        ('static void group_curb_draw(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '\n'
         '    texture_set_stage();\n',
         'static void group_curb_draw(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '\n'
         '    if (!FRAME_DRAWS() || !zlive_point_in_view(work->pos.x, work->pos.y, work->pos.z, 80.0F)) {\n'
         '        return;\n'
         '    }\n'
         '    texture_set_stage();\n'),
        ('    case PART_STAND:\n'
         '        group_curb_draw(task);\n'
         '        collision_register(work);\n'
         '        break;\n',
         '    case PART_STAND:\n'
         '        group_curb_draw(task);\n'
         '        if (demo_playing || player_work[0] == NULL ||\n'
         '            (work->pos.x - player_work[0]->pos.x < 180.0F &&\n'
         '             work->pos.x - player_work[0]->pos.x > -180.0F &&\n'
         '             work->pos.z - player_work[0]->pos.z < 180.0F &&\n'
         '             work->pos.z - player_work[0]->pos.z > -180.0F)) {\n'
         '            collision_register(work);\n'
         '        }\n'
         '        break;\n'),
    ],
    'modules/stg04/street_plant_1.c': [
        ('#include "system/util.h"\n',
         '#include "system/util.h"\n#include "player/player.h"\n#include "progress/demo.h"\n'
         '#include "system/frame.h"\n#include "system/port.h"\n'
         'extern int zlive_point_in_view(float x, float y, float z, float r);\n'),
        ('static void street_plant_1_draw(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '\n'
         '    njPushMatrix(NULL);\n',
         'static void street_plant_1_draw(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '\n'
         '    if (!FRAME_DRAWS() || !zlive_point_in_view(work->pos.x, work->pos.y, work->pos.z, 85.0F)) {\n'
         '        return;\n'
         '    }\n'
         '    njPushMatrix(NULL);\n'),
        ('        if (!placement_editing(task)) {\n'
         '            collision_register(work);\n'
         '        }\n',
         '        if (!placement_editing(task)) {\n'
         '            if (demo_playing || player_work[0] == NULL ||\n'
         '                (work->pos.x - player_work[0]->pos.x < 160.0F &&\n'
         '                 work->pos.x - player_work[0]->pos.x > -160.0F &&\n'
         '                 work->pos.z - player_work[0]->pos.z < 160.0F &&\n'
         '                 work->pos.z - player_work[0]->pos.z > -160.0F)) {\n'
         '                collision_register(work);\n'
         '            }\n'
         '        }\n'),
    ],
    'modules/adv02/grass.c': [
        ('#include <sg_xpt.h>\n',
         '#include <sg_xpt.h>\n#include "zmotion.h"\n#include "zfeat.h"\n'),
        ('    case GRASS_STILL:\n'
         '        if (player_in_range(&work->pos, GRASS_NEAR) == 1) {\n',
         '    case GRASS_STILL:\n'
         '        if (__builtin_expect(zfeat_mode(ZFEAT_FLORA_FAUNA) >= 1, 0)) break;\n'
         '        if (player_work[0] != NULL) {\n'
         '            Float dx = work->pos.x - player_work[0]->pos.x;\n'
         '            Float dz = work->pos.z - player_work[0]->pos.z;\n'
         '            if (dx > GRASS_NEAR || dx < -GRASS_NEAR || dz > GRASS_NEAR || dz < -GRASS_NEAR) {\n'
         '                break;\n'
         '            }\n'
         '        }\n'
         '        if (player_in_range(&work->pos, GRASS_NEAR) == 1) {\n'),
        ('static void grass_draw(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '    Angle ang;\n'
         '\n'
         '    texture_set_stage();\n',
         'static void grass_draw(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '    Angle ang;\n'
         '\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FLORA_FAUNA) >= 2, 0) ||\n'
         '        !zlive_point_in_view(work->pos.x, work->pos.y, work->pos.z, 35.0F)) {\n'
         '        work->flags &= ~GRASS_MOVING;\n'
         '        return;\n'
         '    }\n'
         '    texture_set_stage();\n'),
        ('    case GRASS_STILL:\n'
         '        if (player_in_range(&work->pos, BIG_GRASS_NEAR) == 1) {\n',
         '    case GRASS_STILL:\n'
         '        if (__builtin_expect(zfeat_mode(ZFEAT_FLORA_FAUNA) >= 1, 0)) break;\n'
         '        if (player_work[0] != NULL) {\n'
         '            Float dx = work->pos.x - player_work[0]->pos.x;\n'
         '            Float dz = work->pos.z - player_work[0]->pos.z;\n'
         '            if (dx > BIG_GRASS_NEAR || dx < -BIG_GRASS_NEAR || dz > BIG_GRASS_NEAR || dz < -BIG_GRASS_NEAR) {\n'
         '                break;\n'
         '            }\n'
         '        }\n'
         '        if (player_in_range(&work->pos, BIG_GRASS_NEAR) == 1) {\n'),
        ('static void big_grass_draw(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '    Angle ang;\n'
         '\n'
         '    texture_set_stage();\n',
         'static void big_grass_draw(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '    Angle ang;\n'
         '\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FLORA_FAUNA) >= 2, 0) ||\n'
         '        !zlive_point_in_view(work->pos.x, work->pos.y, work->pos.z, 55.0F)) {\n'
         '        work->flags &= ~GRASS_MOVING;\n'
         '        return;\n'
         '    }\n'
         '    texture_set_stage();\n'),
    ],
    'src/player/player.c': [
        ('#include "player/player.h"\n',
         '#include "player/player.h"\nextern int zstrip_weld_enabled(void);\nstatic struct weld *zweld_restored_tbl[8];\n'),
        ('                pose_get_matrix(weld->node_a, &player_weld_matrix_a);\n'
         '                if (weld->object_b != NULL) {\n',
         '                if (weld->object_b != NULL) {\n'
         '                    int zslot = work != NULL ? ((int)PLAYER_VARS(work)->character & 7) : 0;\n'
         '                    if (__builtin_expect(!zstrip_weld_enabled(), 0)) {\n'
         '                        if (zweld_restored_tbl[zslot] != anim->welds) {\n'
         '                            struct weld *rw = anim->welds;\n'
         '                            for (; rw->base != NULL; rw++) {\n'
         '                                if (rw->object_b != NULL && rw->vertices != NULL) {\n'
         '                                    NJS_POINT3 *pa = rw->object_a->model->points;\n'
         '                                    NJS_VECTOR *na = rw->object_a->model->normals;\n'
         '                                    NJS_POINT3 *pb = rw->object_b->model->points;\n'
         '                                    NJS_VECTOR *nb = rw->object_b->model->normals;\n'
         '                                    Uint16 wi;\n'
         '                                    for (wi = 0; wi < rw->count; wi++) {\n'
         '                                        pa[rw->indices[wi * 2]] = rw->vertices[wi * 4];\n'
         '                                        if (na) na[rw->indices[wi * 2]] = rw->vertices[(wi * 4) + 1];\n'
         '                                        pb[rw->indices[(wi * 2) + 1]] = rw->vertices[(wi * 4) + 2];\n'
         '                                        if (nb) nb[rw->indices[(wi * 2) + 1]] = rw->vertices[(wi * 4) + 3];\n'
         '                                    }\n'
         '                                }\n'
         '                            }\n'
         '                            zweld_restored_tbl[zslot] = anim->welds;\n'
         '                        }\n'
         '                        weld++;\n'
         '                        continue;\n'
         '                    }\n'
         '                    zweld_restored_tbl[zslot] = NULL;\n'
         '                }\n'
         '                pose_get_matrix(weld->node_a, &player_weld_matrix_a);\n'
         '                if (weld->object_b != NULL) {\n'),
        ('''    point = (const unsigned char *)pos;
    x = *(const Float *)point;
    point += sizeof(Float);
    y = *(const Float *)point;
    point += sizeof(Float);
    z = *(const Float *)point;
    for (i = 0; i < 2; i++) {
        struct task_work *work;
        struct collision_work *collision;
        const unsigned char *center;
        NJS_POINT3 to;
        Float gap;

        if ((work = player_work[i]) == NULL) {
            continue;
        }
        collision = work->collision;
        if (collision == NULL) {
            continue;
        }
        /* @hack spelling: the center read through a byte cursor too (FMOV.S
         * @R4+,FR3 at 0x8c0818d2); through the members, 42 of 67 words
         * differ */
        center = (const unsigned char *)&collision->shapes->center;
        to.x = *(const Float *)center - x;
        center += sizeof(Float);
        to.y = *(const Float *)center - y;
        center += sizeof(Float);
        to.z = *(const Float *)center - z;
        gap = njScalor(&to);
        gap -= radius;
        if (gap < 0.0F) {
            return i + 1;
        }
    }''',
         '''    if (radius <= 0.0F) {
        return 0;
    }
    point = (const unsigned char *)pos;
    x = *(const Float *)point;
    point += sizeof(Float);
    y = *(const Float *)point;
    point += sizeof(Float);
    z = *(const Float *)point;
    for (i = 0; i < 2; i++) {
        struct task_work *work;
        struct collision_work *collision;
        const NJS_POINT3 *c;
        Float dx, dy, dz;

        if ((work = player_work[i]) == NULL) {
            continue;
        }
        collision = work->collision;
        if (collision == NULL) {
            continue;
        }
        c = &collision->shapes->center;
        dx = c->x - x;
        if (__builtin_fabsf(dx) >= radius) {
            continue;
        }
        dz = c->z - z;
        if (__builtin_fabsf(dz) >= radius) {
            continue;
        }
        dy = c->y - y;
        if (__builtin_fabsf(dy) >= radius) {
            continue;
        }
        {
            NJS_POINT3 to;
            to.x = dx;
            to.y = dy;
            to.z = dz;
            if (njScalor(&to) - radius < 0.0F) {
                return i + 1;
            }
        }
    }'''),
    ],
    'src/object/common.c': [
        ('#include "system/util.h"\n',
         '#include "system/util.h"\n#include "system/port.h"\n'),
        ('    if (!texture_set_stage()) {\n'
         '        njSetTexture(MODEL(work)->texlist);\n'
         '    }\n'
         '    njPushMatrix(NULL);\n'
         '    njTranslateV(NULL, &work->pos);\n'
         '    TURN(njRotateZ, work->ang.z);\n'
         '    TURN(njRotateX, work->ang.x);\n'
         '    TURN(njRotateY, work->ang.y);\n'
         '    draw_tree(MODEL(work)->object);\n',
         '    if (!texture_set_stage()) {\n'
         '        njSetTexture(MODEL(work)->texlist);\n'
         '    }\n'
         '    if (!FRAME_DRAWS()) {\n'
         '        return;\n'
         '    }\n'
         '    njPushMatrix(NULL);\n'
         '    njTranslateV(NULL, &work->pos);\n'
         '    TURN(njRotateZ, work->ang.z);\n'
         '    TURN(njRotateX, work->ang.x);\n'
         '    TURN(njRotateY, work->ang.y);\n'
         '    draw_tree(MODEL(work)->object);\n'),
        ('    if (!texture_set_stage()) {\n'
         '        njSetTexture(MODEL(work)->texlist);\n'
         '    }\n'
         '    njPushMatrix(NULL);\n'
         '    njTranslateV(NULL, &work->pos);\n'
         '    TURN(njRotateZ, work->ang.z);\n'
         '    TURN(njRotateX, work->ang.x);\n'
         '    TURN(njRotateY, work->ang.y);\n'
         '    njScale(NULL, work->scl.x + 1.0F, work->scl.y + 1.0F, work->scl.z + 1.0F);\n',
         '    if (!texture_set_stage()) {\n'
         '        njSetTexture(MODEL(work)->texlist);\n'
         '    }\n'
         '    if (!FRAME_DRAWS()) {\n'
         '        return;\n'
         '    }\n'
         '    njPushMatrix(NULL);\n'
         '    njTranslateV(NULL, &work->pos);\n'
         '    TURN(njRotateZ, work->ang.z);\n'
         '    TURN(njRotateX, work->ang.x);\n'
         '    TURN(njRotateY, work->ang.y);\n'
         '    njScale(NULL, work->scl.x + 1.0F, work->scl.y + 1.0F, work->scl.z + 1.0F);\n'),
        ('    if (!texture_set_stage()) {\n'
         '        njSetTexture(WORLD_MODEL(work)->texlist);\n'
         '    }\n'
         '    njPushMatrix(NULL);\n',
         '    if (!texture_set_stage()) {\n'
         '        njSetTexture(WORLD_MODEL(work)->texlist);\n'
         '    }\n'
         '    if (!FRAME_DRAWS()) {\n'
         '        return;\n'
         '    }\n'
         '    njPushMatrix(NULL);\n'),
        ('    if (!texture_set_stage()) {\n'
         '        njSetTexture(ACTION(work)->texlist);\n'
         '    }\n'
         '    njPushMatrix(NULL);\n',
         '    if (!texture_set_stage()) {\n'
         '        njSetTexture(ACTION(work)->texlist);\n'
         '    }\n'
         '    if (!FRAME_DRAWS()) {\n'
         '        return;\n'
         '    }\n'
         '    njPushMatrix(NULL);\n'),
    ],
    'modules/stg02/dandelion.c': [
        ('#include "system/util.h"\n',
         '#include "system/util.h"\n#include "system/frame.h"\n#include "system/port.h"\n#include "zfeat.h"\n'
         'extern int zlive_point_in_view(float x, float y, float z, float r);\n'),
        ('    if (placement_try_leave(task)) {\n'
         '        return;\n'
         '    }\n'
         '    switch (work->mode) {\n',
         '    if (placement_try_leave(task)) {\n'
         '        return;\n'
         '    }\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FLORA_FAUNA) >= 2, 0)) {\n'
         '        return;\n'
         '    }\n'
         '    switch (work->mode) {\n'),
        ('    case FLOWER_RUN:\n'
         '        windy_dandelion_draw(task);\n'
         '        windy_dandelion_find_head(work);\n',
         '    case FLOWER_RUN:\n'
         '        windy_dandelion_draw(task);\n'
         '        if (__builtin_expect(zfeat_mode(ZFEAT_FLORA_FAUNA) == 1 && (zfeat_frame_seq & 1u) != 0u, 0)) {\n'
         '            break;\n'
         '        }\n'
         '        windy_dandelion_find_head(work);\n'),
        ('static void windy_dandelion_draw(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '    NJS_OBJECT *head = &windy_dandelion_head_object;\n'
         '    Float *at;\n'
         '    Angle ang;\n'
         '\n'
         '    texture_set_stage();\n',
         'static void windy_dandelion_draw(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '    NJS_OBJECT *head = &windy_dandelion_head_object;\n'
         '    Float *at;\n'
         '    Angle ang;\n'
         '\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FLORA_FAUNA) >= 2, 0) ||\n'
         '        !FRAME_DRAWS() || !zlive_point_in_view(work->pos.x, work->pos.y, work->pos.z, 35.0F)) {\n'
         '        return;\n'
         '    }\n'
         '    texture_set_stage();\n'),
        ('static void windy_dandelion_seed_draw(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '    struct task_work *parent = task->parent->work;\n'
         '    Angle ang;\n'
         '\n'
         '    texture_set_stage();\n',
         'static void windy_dandelion_seed_draw(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '    struct task_work *parent = task->parent->work;\n'
         '    Angle ang;\n'
         '\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FLORA_FAUNA) >= 2, 0) ||\n'
         '        !FRAME_DRAWS() ||\n'
         '        !zlive_point_in_view(work->pos.x + HEAD(parent).x, work->pos.y + HEAD(parent).y,\n'
         '                             work->pos.z + HEAD(parent).z, 25.0F)) {\n'
         '        return;\n'
         '    }\n'
         '    texture_set_stage();\n'),
        ('static void windy_popo_draw(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '    NJS_OBJECT *head;\n'
         '    NJS_OBJECT *head_2;\n'
         '    Float *at;\n'
         '    Angle ang;\n'
         '\n'
         '    texture_set_stage();\n',
         'static void windy_popo_draw(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '    NJS_OBJECT *head;\n'
         '    NJS_OBJECT *head_2;\n'
         '    Float *at;\n'
         '    Angle ang;\n'
         '\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FLORA_FAUNA) >= 2, 0) ||\n'
         '        !FRAME_DRAWS() || !zlive_point_in_view(work->pos.x, work->pos.y, work->pos.z, 35.0F)) {\n'
         '        return;\n'
         '    }\n'
         '    texture_set_stage();\n'),
    ],
    'src/enemy/sai.c': [
        ('#include "system/util.h"\n',
         '#include "system/util.h"\n#include "event/play.h"\n#include "progress/demo.h"\n'),
        ('static void sai_update(struct task_work *work, struct lockon_target *record)\n'
         '{\n'
         '    sai_roll_treads(work, record);\n'
         '    sai_move(work, record);\n'
         '    enemy_collide(work, record);\n'
         '    sai_take_hit(work, record);\n'
         '    sai_animate(work, record);\n'
         '}\n',
         'static void sai_update(struct task_work *work, struct lockon_target *record)\n'
         '{\n'
         '    /* LOD de patrulha distante: fora de demos/cutscenes, quando o RhinoTank passeia\n'
         '     * longe do jogador (> 350 u, fora do alcance de sai_look), decima em 4x o sweep\n'
         '     * pesado de enemy_collide mantendo sai_take_hit, sai_animate e collision_register. */\n'
         '    if (!demo_playing && !event_in_control() &&\n'
         '        (work->mode == SAI_DRIVE || work->mode == SAI_TURN) &&\n'
         '        player_work[0] != NULL && (work->tick & 3) != 0) {\n'
         '        Float dx = player_work[0]->pos.x - work->pos.x;\n'
         '        Float dy = player_work[0]->pos.y - work->pos.y;\n'
         '        Float dz = player_work[0]->pos.z - work->pos.z;\n'
         '        if (dx * dx + dy * dy + dz * dz > 122500.0F) {\n'
         '            sai_take_hit(work, record);\n'
         '            sai_animate(work, record);\n'
         '            return;\n'
         '        }\n'
         '    }\n'
         '    sai_roll_treads(work, record);\n'
         '    sai_move(work, record);\n'
         '    enemy_collide(work, record);\n'
         '    sai_take_hit(work, record);\n'
         '    sai_animate(work, record);\n'
         '}\n'),
    ],
    'modules/stg02/grass.c': [
        ('#include "system/util.h"\n',
         '#include "system/util.h"\n#include "system/frame.h"\n#include "system/port.h"\n#include "zfeat.h"\n'
         'extern int zlive_point_in_view(float x, float y, float z, float r);\n'),
        ('static void windy_grass_draw(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '\n'
         '    texture_set_stage();\n',
         'static void windy_grass_draw(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FLORA_FAUNA) >= 2, 0) ||\n'
         '        !FRAME_DRAWS() || !zlive_point_in_view(work->pos.x, work->pos.y, work->pos.z, 30.0F)) {\n'
         '        return;\n'
         '    }\n'
         '    texture_set_stage();\n'),
    ],
    'modules/stg02/tree.c': [
        ('#include "system/util.h"\n',
         '#include "system/util.h"\n#include "system/frame.h"\n#include "system/port.h"\n'
         'extern int zlive_point_in_view(float x, float y, float z, float r);\n'),
        ('    if (VARS(work)->frame >= action->motion->nbFrame) {\n'
         '        VARS(work)->frame = 0.0F;\n'
         '    }\n'
         '    texture_set_stage();\n',
         '    if (VARS(work)->frame >= action->motion->nbFrame) {\n'
         '        VARS(work)->frame = 0.0F;\n'
         '    }\n'
         '    if (!FRAME_DRAWS() || !zlive_point_in_view(work->pos.x, work->pos.y, work->pos.z, 130.0F)) {\n'
         '        return;\n'
         '    }\n'
         '    texture_set_stage();\n'),
    ],
    'modules/stg02/rotors.c': [
        ('#include "system/util.h"\n',
         '#include "system/util.h"\n#include "system/frame.h"\n#include "system/port.h"\n'),
        ('        windy_hasie_draw(task);\n'
         '        collision_register(work);\n',
         '        if (FRAME_DRAWS()) {\n'
         '            windy_hasie_draw(task);\n'
         '        }\n'
         '        collision_register(work);\n'),
    ],
    'modules/stg01/palms.c': [
        ('#include "system/util.h"\n',
         '#include "system/util.h"\n#include "system/frame.h"\n#include "system/port.h"\n'),
        ('    texture_set_stage();\n'
         '    njPushMatrix(NULL);\n'
         '    njTranslate(NULL, work->pos.x, work->pos.y, work->pos.z);\n',
         '    texture_set_stage();\n'
         '    if (!FRAME_DRAWS()) {\n'
         '        return;\n'
         '    }\n'
         '    njPushMatrix(NULL);\n'
         '    njTranslate(NULL, work->pos.x, work->pos.y, work->pos.z);\n'),
    ],
    'modules/stg01/parasol.c': [
        ('#include "system/util.h"\n',
         '#include "system/util.h"\n#include "system/frame.h"\n#include "system/port.h"\n'),
        ('static void beach_parasol_draw(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '    Angle ang;\n'
         '\n'
         '    texture_set_stage();\n',
         'static void beach_parasol_draw(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '    Angle ang;\n'
         '\n'
         '    texture_set_stage();\n'
         '    if (!FRAME_DRAWS()) {\n'
         '        return;\n'
         '    }\n'),
    ],
    'modules/adv00/street_light.c': [
        ('#include "system/util.h"\n',
         '#include "system/util.h"\n#include "system/port.h"\n'
         'extern int zlive_point_in_view(float x, float y, float z, float r);\n'),
        ('static void street_light_draw(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n',
         'static void street_light_draw(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '    if (!FRAME_DRAWS() || !zlive_point_in_view(work->pos.x, work->pos.y + 20.0F, work->pos.z, 45.0F)) {\n'
         '        return;\n'
         '    }\n'),
    ],
    'src/player/weld.c': [
        ('#include "player/weld.h"\n',
         '#include "player/weld.h"\nextern int zstrip_weld_enabled(void);\nstatic struct weld *zweld_cut_tbl[8];\n'),
        ('                pose_get_matrix(weld->node_a, &weld_matrix_a);\n'
         '                if (weld->object_b != NULL) {\n',
         '                if (weld->object_b != NULL) {\n'
         '                    int zslot = player & 7;\n'
         '                    if (__builtin_expect(!zstrip_weld_enabled(), 0)) {\n'
         '                        if (zweld_cut_tbl[zslot] != anim->welds) {\n'
         '                            struct weld *rw = anim->welds;\n'
         '                            for (; rw->base != NULL; rw++) {\n'
         '                                if (rw->object_b != NULL && rw->vertices != NULL) {\n'
         '                                    NJS_POINT3 *pa = rw->object_a->model->points;\n'
         '                                    NJS_VECTOR *na = rw->object_a->model->normals;\n'
         '                                    NJS_POINT3 *pb = rw->object_b->model->points;\n'
         '                                    NJS_VECTOR *nb = rw->object_b->model->normals;\n'
         '                                    Uint16 wi;\n'
         '                                    for (wi = 0; wi < rw->count; wi++) {\n'
         '                                        pa[rw->indices[wi * 2]] = rw->vertices[wi * 4];\n'
         '                                        if (na) na[rw->indices[wi * 2]] = rw->vertices[(wi * 4) + 1];\n'
         '                                        pb[rw->indices[(wi * 2) + 1]] = rw->vertices[(wi * 4) + 2];\n'
         '                                        if (nb) nb[rw->indices[(wi * 2) + 1]] = rw->vertices[(wi * 4) + 3];\n'
         '                                    }\n'
         '                                }\n'
         '                            }\n'
         '                            zweld_cut_tbl[zslot] = anim->welds;\n'
         '                        }\n'
         '                        continue;\n'
         '                    }\n'
         '                    zweld_cut_tbl[zslot] = NULL;\n'
         '                }\n'
         '                pose_get_matrix(weld->node_a, &weld_matrix_a);\n'
         '                if (weld->object_b != NULL) {\n'),
    ],
    'src/camera/camera.c': [
        ('static void camera_run_mode(struct task_work *work)\n',
         'extern int zstrip_freecam_mode(void);\n'
         'extern void zsys_right_stick(int *rx, int *ry);\n'
         'static void zcam_apply_right_stick(void)\n'
         '{\n'
         '    int fmode = zstrip_freecam_mode();\n'
         '    int rx = 0, ry = 0, sign;\n'
         '    Angle dyaw, dpitch;\n'
         '\n'
         '    if (!fmode || camera_action_state != ACTION_NONE ||\n'
         '        !pad_is_enabled() || !pad_player_is_enabled(0) ||\n'
         '        player_work[0] == NULL || camera_control->level > CAMERA_LEVEL_AREA ||\n'
         '        camera_control->mode == CAMERA_MODE_SURVEY) {\n'
         '        return;\n'
         '    }\n'
         '    zsys_right_stick(&rx, &ry);\n'
         '    if (rx == 0 && ry == 0) {\n'
         '        return;\n'
         '    }\n'
         '    sign = (fmode == 2) ? -1 : 1;\n'
         '    dyaw = (Angle)(-sign * rx * 5);\n'
         '    dpitch = (Angle)(sign * ry * 3);\n'
         '    if (camera_control->type == CAMERA_FROM_TARGET) {\n'
         '        Angle nx = camera_state->ang_x - dpitch;\n'
         '        if (nx < -0x3400) nx = -0x3400;\n'
         '        if (nx > 0x1800) nx = 0x1800;\n'
         '        camera_state->ang_y += dyaw;\n'
         '        camera_state->ang_x = nx;\n'
         '    } else if (camera_control->type == CAMERA_LOOK_AT) {\n'
         '        Float dx = camera_state->pos.x - camera_state->target.x;\n'
         '        Float dy = camera_state->pos.y - camera_state->target.y;\n'
         '        Float dz = camera_state->pos.z - camera_state->target.z;\n'
         '        Float dist = njSqrt(dx * dx + dy * dy + dz * dz);\n'
         '        if (dist > 1.0F) {\n'
         '            Float horiz = njSqrt(dx * dx + dz * dz);\n'
         '            Angle yaw = (Angle)(atan2f(dx, dz) * ANGLE_PER_RADIAN) + dyaw;\n'
         '            Angle el = (Angle)(atan2f(dy, horiz) * ANGLE_PER_RADIAN) + dpitch;\n'
         '            NJS_POINT3 cur = camera_state->pos;\n'
         '            NJS_VECTOR move;\n'
         '            struct angles sweep_ang = {0, 0, 0};\n'
         '            Float nh;\n'
         '            if (el < -0x1800) el = -0x1800;\n'
         '            if (el > 0x3400) el = 0x3400;\n'
         '            nh = dist * njCos(el);\n'
         '            move.x = (camera_state->target.x + nh * njSin(yaw)) - cur.x;\n'
         '            move.y = (camera_state->target.y + dist * njSin(el)) - cur.y;\n'
         '            move.z = (camera_state->target.z + nh * njCos(yaw)) - cur.z;\n'
         '            if (!camera_sweep_hits(&cur, &move, &sweep_ang, 3.0F)) {\n'
         '                camera_state->pos.x = cur.x + move.x;\n'
         '                camera_state->pos.y = cur.y + move.y;\n'
         '                camera_state->pos.z = cur.z + move.z;\n'
         '            }\n'
         '        }\n'
         '    }\n'
         '}\n'
         'static void camera_run_mode(struct task_work *work)\n'),
        ('    switch (camera_control->type) {\n'
         '    case CAMERA_AT_ANGLES:\n'
         '        camera_place_at_angles(work);\n',
         '    zcam_apply_right_stick();\n'
         '    switch (camera_control->type) {\n'
         '    case CAMERA_AT_ANGLES:\n'
         '        camera_place_at_angles(work);\n'),
    ],
    # =========================================================================
    # T25 + T26: LOD logico de IAs secundarias + Sub-Menu EFEITOS DE FASE & CPU
    # =========================================================================
    'src/player/tails.c': [
        ('void tails_step(struct task *task)\n{\n',
         'extern int znpc_skip_tails_step(void);\n'
         'void tails_step(struct task *task)\n{\n'
         '    if (__builtin_expect(znpc_skip_tails_step(), 0)) {\n'
         '        return;\n'
         '    }\n')],
    'src/player/npc.c': [
        ('#include "system/timer.h"\n',
         '#include "system/timer.h"\n#include "zfeat.h"\n'),
        ('    case NPC_FOLLOW:\n'
         '        if ((per_info[1]->on & PAD_ANY_BUT_START) ||\n'
         '            (Float)(per_info[1]->x1 << 8) != 0.0F ||\n'
         '            (Float)(per_info[1]->y1 << 8) != 0.0F) {\n'
         '            pad_enable_player(1);\n'
         '            work->mode = NPC_PAD;\n'
         '        } else {\n'
         '            pad_disable_player(1);\n'
         '        }\n',
         '    case NPC_FOLLOW:\n'
         '        if ((per_info[1]->on & PAD_ANY) ||\n'
         '            (Float)(per_info[1]->x1 << 8) != 0.0F ||\n'
         '            (Float)(per_info[1]->y1 << 8) != 0.0F) {\n'
         '            if (follower->pos.y > 100000.0F) {\n'
         '                npc_place_behind(leader, &follower->pos, START_BEHIND);\n'
         '            }\n'
         '            pad_enable_player(1);\n'
         '            work->mode = NPC_PAD;\n'
         '        } else if (__builtin_expect(zfeat_mode(ZFEAT_PARTNER_AI) >= 2, 0)) {\n'
         '            follower->pos = leader->pos;\n'
         '            follower->pos.y += HIDDEN_HEIGHT;\n'
         '            player_set_history(1, 0, &follower_task->work->pos, NULL);\n'
         '            break;\n'
         '        } else {\n'
         '            pad_disable_player(1);\n'
         '        }\n')],
    'src/player/amy_bird.c': [
        ('#include <sg_xpt.h>\n',
         '#include <sg_xpt.h>\n#include "zfeat.h"\n'),
        ('static void bird_step(struct task *task)\n{\n',
         'static void bird_step(struct task *task)\n{\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FLORA_FAUNA) >= 2, 0)) return;\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FLORA_FAUNA) == 1 && (zfeat_frame_seq & 1u) != 0u, 0)) return;\n'),
        ('static void bird_draw(struct task *task)\n{\n',
         'static void bird_draw(struct task *task)\n{\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FLORA_FAUNA) >= 2, 0)) return;\n')],
    'src/animal/animal.c': [
        ('#include "system/util.h"\n',
         '#include "system/util.h"\n#include "zfeat.h"\n'),
        ('    if (FLAGS(work) & ANIMAL_GONE) {\n'
         '        task_destroy(task);\n'
         '        return;\n'
         '    }\n',
         '    if (FLAGS(work) & ANIMAL_GONE) {\n'
         '        task_destroy(task);\n'
         '        return;\n'
         '    }\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FLORA_FAUNA) >= 1, 0) &&\n'
         '        !(FLAGS(work) & ANIMAL_BARRIER) && VARS(work)->age > 45) {\n'
         '        if (zfeat_mode(ZFEAT_FLORA_FAUNA) >= 2) {\n'
         '            task_destroy(task);\n'
         '            return;\n'
         '        }\n'
         '        if ((zfeat_frame_seq & 1u) != 0u) {\n'
         '            return;\n'
         '        }\n'
         '    }\n')],
    'src/collision/ground.c': [
        ('#include <sg_xpt.h>\n',
         '#include <sg_xpt.h>\n#include "zfeat.h"\n'),
        ('    if (frame_step == 0) {\n'
         '        scale = SHADOW_SCALE(1.0F, work->pos.y - height);\n',
         '    if (frame_step == 0 && zfeat_mode(ZFEAT_SHADOWS) == 0) {\n'
         '        scale = SHADOW_SCALE(1.0F, work->pos.y - height);\n'),
        ('    if (frame_step == 0) {\n'
         '        scale = SHADOW_SCALE(scale, work->pos.y - floor);\n'
         '        texture_set_regular();\n'
         '        njPushMatrix(NULL);\n'
         '        njTranslate(NULL, work->pos.x, floor + SHADOW_LIFT, work->pos.z);\n'
         '        TURN(njRotateZ, slope.z);\n',
         '    if (frame_step == 0 && zfeat_mode(ZFEAT_SHADOWS) < 2) {\n'
         '        scale = SHADOW_SCALE(scale, work->pos.y - floor);\n'
         '        texture_set_regular();\n'
         '        njPushMatrix(NULL);\n'
         '        njTranslate(NULL, work->pos.x, floor + SHADOW_LIFT, work->pos.z);\n'
         '        TURN(njRotateZ, slope.z);\n'),
        ('    if (frame_step == 0) {\n'
         '        texture_set_regular();\n'
         '        njPushMatrix(NULL);\n'
         '        njTranslateV(NULL, pos);\n',
         '    if (frame_step == 0 && zfeat_mode(ZFEAT_SHADOWS) < 2) {\n'
         '        texture_set_regular();\n'
         '        njPushMatrix(NULL);\n'
         '        njTranslateV(NULL, pos);\n'),
        ('    if (frame_step == 0) {\n'
         '        scale = SHADOW_SCALE(scale, work->pos.y - floor);\n'
         '        texture_set_regular();\n'
         '        njPushMatrix(NULL);\n'
         '        njTranslate(NULL, work->pos.x, floor + SHADOW_LIFT, work->pos.z);\n'
         '        TURN(njRotateZ, slope->z);\n',
         '    if (frame_step == 0 && zfeat_mode(ZFEAT_SHADOWS) < 2) {\n'
         '        scale = SHADOW_SCALE(scale, work->pos.y - floor);\n'
         '        texture_set_regular();\n'
         '        njPushMatrix(NULL);\n'
         '        njTranslate(NULL, work->pos.x, floor + SHADOW_LIFT, work->pos.z);\n'
         '        TURN(njRotateZ, slope->z);\n')],
    'src/object/ring.c': [
        ('#include <sg_xpt.h>\n',
         '#include <sg_xpt.h>\n#include "zfeat.h"\n'),
        ('            if (work->scl.y != -GROUND_FAR) {\n'
         '                shadow_draw_at_height(work, work->scl.y);\n'
         '            }\n',
         '            if (work->scl.y != -GROUND_FAR && zfeat_mode(ZFEAT_SHADOWS) == 0) {\n'
         '                shadow_draw_at_height(work, work->scl.y);\n'
         '            }\n')],
    'src/effect/lens.c': [
        ('#include "system/util.h"\n',
         '#include "system/util.h"\n#include "zfeat.h"\n'),
        ('void lens_draw(NJS_POINT3 *pos)\n{\n',
         'void lens_draw(NJS_POINT3 *pos)\n{\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FX_GLARE) >= 2, 0)) return;\n')],
    'src/effect/dust.c': [
        ('#include "system/util.h"\n',
         '#include "system/util.h"\n#include "system/frame.h"\n#include "zfeat.h"\n'),
        ('void dust_create(NJS_POINT3 *pos, const NJS_VECTOR *speed, Float scale)\n{\n',
         'void dust_create(NJS_POINT3 *pos, const NJS_VECTOR *speed, Float scale)\n{\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FX_GLARE) >= 2 ||\n'
         '                         (zfeat_mode(ZFEAT_FX_GLARE) == 1 && (zfeat_frame_seq & 1u) != 0u), 0)) return;\n')],
    'src/effect/spark.c': [
        ('#include <sg_xpt.h>\n',
         '#include <sg_xpt.h>\n#include "system/frame.h"\n#include "zfeat.h"\n'),
        ('void spark_create(NJS_POINT3 *pos, NJS_VECTOR *speed, Float unused)\n{\n',
         'void spark_create(NJS_POINT3 *pos, NJS_VECTOR *speed, Float unused)\n{\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FX_GLARE) >= 2 ||\n'
         '                         (zfeat_mode(ZFEAT_FX_GLARE) == 1 && (zfeat_frame_seq & 1u) != 0u), 0)) return;\n')],
    'modules/stg01/footprints.c': [
        ('#include "system/util.h"\n',
         '#include "system/util.h"\n#include "zfeat.h"\n'),
        ('static void footprints_run(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '    /* NOLINTNEXTLINE(bugprone-signed-char-misuse) */\n'
         '    int number = work->submode;\n',
         'static void footprints_run(struct task *task)\n'
         '{\n'
         '    struct task_work *work = task->work;\n'
         '    /* NOLINTNEXTLINE(bugprone-signed-char-misuse) */\n'
         '    int number = work->submode;\n'
         '    {\n'
         '        int zfp = zfeat_mode(ZFEAT_FOOTPRINTS);\n'
         '        if (__builtin_expect(zfp >= 2 || (zfp == 1 && number != 0), 0)) {\n'
         '            return;\n'
         '        }\n'
         '    }\n')],
    'modules/stg01/seagull.c': [
        ('#include "system/util.h"\n',
         '#include "system/util.h"\n#include "system/frame.h"\n#include "zfeat.h"\n'),
        ('void beach_seagull_step(struct task *task)\n{\n',
         'void beach_seagull_step(struct task *task)\n{\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FLORA_FAUNA) >= 2, 0)) return;\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FLORA_FAUNA) == 1 && (zfeat_frame_seq & 1u) != 0u, 0)) return;\n')],
    'modules/stg01/school.c': [
        ('#include "system/util.h"\n',
         '#include "system/util.h"\n#include "system/frame.h"\n#include "zfeat.h"\n'),
        ('static void beach_school_run(struct task *task)\n{\n',
         'static void beach_school_run(struct task *task)\n{\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FLORA_FAUNA) >= 1, 0)) {\n'
         '        if (zfeat_mode(ZFEAT_FLORA_FAUNA) >= 2 || (zfeat_frame_seq & 1u) != 0u) return;\n'
         '    }\n'),
        ('static void beach_school_draw(struct task *task)\n{\n',
         'static void beach_school_draw(struct task *task)\n{\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FLORA_FAUNA) >= 2, 0)) return;\n')],
    'modules/stg01/sea.c': [
        ('#include <sg_xpt.h>\n',
         '#include <sg_xpt.h>\n#include "zfeat.h"\n'),
        ('static void beach_sea_step(struct task *task)\n{\n',
         'static void beach_sea_step(struct task *task)\n{\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_MIRRORS_WATER) >= 1, 0)) return;\n'),
        ('static void beach_sea_draw(struct task *task)\n{\n',
         'static void beach_sea_draw(struct task *task)\n{\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_MIRRORS_WATER) >= 2, 0)) return;\n')],
    'modules/stg02/wind.c': [
        ('#include <sg_xpt.h>\n',
         '#include <sg_xpt.h>\n#include "system/frame.h"\n#include "zfeat.h"\n'),
        ('static void leaf_blown_step(struct task *task)\n{\n',
         'static void leaf_blown_step(struct task *task)\n{\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_WEATHER) >= 2, 0)) { task_kill(task); return; }\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_WEATHER) == 1 && (zfeat_frame_seq & 1u) != 0u, 0)) return;\n'),
        ('static void leaf_rise_step(struct task *task)\n{\n',
         'static void leaf_rise_step(struct task *task)\n{\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_WEATHER) >= 2, 0)) { task_kill(task); return; }\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_WEATHER) == 1 && (zfeat_frame_seq & 1u) != 0u, 0)) return;\n')],
    'modules/stg03/mirror.c': [
        ('#include <sg_xpt.h>\n',
         '#include <sg_xpt.h>\n#include "system/frame.h"\n#include "zfeat.h"\n'),
        ('static int reflect_draw(struct task *task)\n{\n',
         'static int reflect_draw(struct task *task)\n{\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_MIRRORS_WATER) >= 2 ||\n'
         '                         (zfeat_mode(ZFEAT_MIRRORS_WATER) == 1 && (zfeat_frame_seq & 1u) != 0u), 0)) {\n'
         '        return 0;\n'
         '    }\n')],
    'modules/stg08/snow_trail.c': [
        ('#include <sg_xpt.h>\n',
         '#include <sg_xpt.h>\n#include "zfeat.h"\n'),
        ('static void trail_step(struct task *task)\n{\n',
         'static void trail_step(struct task *task)\n{\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FOOTPRINTS) >= 2, 0)) { task_kill(task); return; }\n'),
        ('static void flake_step(struct task *task)\n{\n',
         'static void flake_step(struct task *task)\n{\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FOOTPRINTS) >= 2, 0)) { task_kill(task); return; }\n')],
    'modules/stg08/snowfall.c': [
        ('#include <sg_xpt.h>\n',
         '#include <sg_xpt.h>\n#include "system/frame.h"\n#include "zfeat.h"\n'),
        ('void snowfall_step(struct task *task)\n{\n',
         'void snowfall_step(struct task *task)\n{\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_WEATHER) >= 2 ||\n'
         '                         (zfeat_mode(ZFEAT_WEATHER) == 1 && (zfeat_frame_seq & 1u) != 0u), 0)) return;\n')],
    'modules/stg09/flies.c': [
        ('#include <sg_xpt.h>\n',
         '#include <sg_xpt.h>\n#include "system/frame.h"\n#include "zfeat.h"\n'),
        ('static void flies_run(struct task *task)\n{\n',
         'static void flies_run(struct task *task)\n{\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FLORA_FAUNA) >= 1, 0)) {\n'
         '        if (zfeat_mode(ZFEAT_FLORA_FAUNA) >= 2 || (zfeat_frame_seq & 1u) != 0u) return;\n'
         '    }\n'),
        ('static void flies_draw(struct task *task)\n{\n',
         'static void flies_draw(struct task *task)\n{\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FLORA_FAUNA) >= 2, 0)) return;\n')],
    'modules/stg12/jellyfish.c': [
        ('#include <sg_xpt.h>\n',
         '#include <sg_xpt.h>\n#include "system/frame.h"\n#include "zfeat.h"\n'),
        ('static void shelter_jellyfish_run(struct task *task)\n{\n',
         'static void shelter_jellyfish_run(struct task *task)\n{\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FLORA_FAUNA) >= 1, 0)) {\n'
         '        if (zfeat_mode(ZFEAT_FLORA_FAUNA) >= 2 || (zfeat_frame_seq & 1u) != 0u) return;\n'
         '    }\n'),
        ('static void shelter_jellyfish_draw(struct task *task)\n{\n',
         'static void shelter_jellyfish_draw(struct task *task)\n{\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FLORA_FAUNA) >= 2, 0)) return;\n')],
    'modules/b_chaos0/rain.c': [
        ('#include <sg_xpt.h>\n',
         '#include <sg_xpt.h>\n#include "zfeat.h"\n'),
        ('static void rain_step(struct task *task)\n{\n    int i;\n\n    for (i = 0; i < rain_drops; i++) {\n',
         'static void rain_step(struct task *task)\n{\n    int i, zm = zfeat_mode(ZFEAT_WEATHER);\n    int zn = (zm >= 2) ? 0 : (zm == 1 ? (rain_drops >> 1) : rain_drops);\n\n    for (i = 0; i < zn; i++) {\n')],
    'modules/adv00/crowd.c': [
        ('#include <sg_xpt.h>\n',
         '#include <sg_xpt.h>\n#include "zfeat.h"\n'),
        ('static void walker_run(struct task *task)\n{\n    struct walker_work *work = WALKER(task);\n',
         'static void walker_run(struct task *task)\n{\n    struct walker_work *work = WALKER(task);\n'
         '    if (!(work->row >= 0.0F && work->row < field_messages.people)) {\n'
         '        int zc = zfeat_mode(ZFEAT_CROWDS);\n'
         '        if (__builtin_expect(zc >= 2 || (zc == 1 && (((unsigned long)task >> 6) & 1ul) != 0ul), 0)) return;\n'
         '    }\n'),
        ('static void walker_draw(struct task *task)\n{\n    struct walker_work *work = WALKER(task);\n',
         'static void walker_draw(struct task *task)\n{\n    struct walker_work *work = WALKER(task);\n'
         '    if (!(work->row >= 0.0F && work->row < field_messages.people)) {\n'
         '        int zc = zfeat_mode(ZFEAT_CROWDS);\n'
         '        if (__builtin_expect(zc >= 2 || (zc == 1 && (((unsigned long)task >> 6) & 1ul) != 0ul), 0)) return;\n'
         '    }\n')],
    'modules/adv02/crowd.c': [
        ('#include <sg_xpt.h>\n',
         '#include <sg_xpt.h>\n#include "zfeat.h"\n'),
        ('static void walker_run(struct task *task)\n{\n    struct walker_work *work = WALKER(task);\n',
         'static void walker_run(struct task *task)\n{\n    struct walker_work *work = WALKER(task);\n'
         '    if (!(work->row >= 0.0F && work->row < field_messages.people)) {\n'
         '        int zc = zfeat_mode(ZFEAT_CROWDS);\n'
         '        if (__builtin_expect(zc >= 2 || (zc == 1 && (((unsigned long)task >> 6) & 1ul) != 0ul), 0)) return;\n'
         '    }\n'),
        ('static void walker_draw(struct task *task)\n{\n    struct walker_work *work = WALKER(task);\n',
         'static void walker_draw(struct task *task)\n{\n    struct walker_work *work = WALKER(task);\n'
         '    if (!(work->row >= 0.0F && work->row < field_messages.people)) {\n'
         '        int zc = zfeat_mode(ZFEAT_CROWDS);\n'
         '        if (__builtin_expect(zc >= 2 || (zc == 1 && (((unsigned long)task >> 6) & 1ul) != 0ul), 0)) return;\n'
         '    }\n')],
    'modules/adv03/crowd.c': [
        ('#include <sg_xpt.h>\n',
         '#include <sg_xpt.h>\n#include "zfeat.h"\n'),
        ('static void walker_run(struct task *task)\n{\n    struct walker_work *work = WALKER(task);\n',
         'static void walker_run(struct task *task)\n{\n    struct walker_work *work = WALKER(task);\n'
         '    if (!(work->row >= 0.0F && work->row < field_messages.people)) {\n'
         '        int zc = zfeat_mode(ZFEAT_CROWDS);\n'
         '        if (__builtin_expect(zc >= 2 || (zc == 1 && (((unsigned long)task >> 6) & 1ul) != 0ul), 0)) return;\n'
         '    }\n'),
        ('static void walker_draw(struct task *task)\n{\n    struct walker_work *work = WALKER(task);\n',
         'static void walker_draw(struct task *task)\n{\n    struct walker_work *work = WALKER(task);\n'
         '    if (!(work->row >= 0.0F && work->row < field_messages.people)) {\n'
         '        int zc = zfeat_mode(ZFEAT_CROWDS);\n'
         '        if (__builtin_expect(zc >= 2 || (zc == 1 && (((unsigned long)task >> 6) & 1ul) != 0ul), 0)) return;\n'
         '    }\n')],
    'modules/adv00/traffic.c': [
        ('#include <sg_xpt.h>\n',
         '#include <sg_xpt.h>\n#include "zfeat.h"\n'),
        ('static void car_step(struct task *task)\n{\n',
         'static void car_step(struct task *task)\n{\n'
         '    {\n'
         '        int zc = zfeat_mode(ZFEAT_CROWDS);\n'
         '        if (__builtin_expect(zc >= 2 || (zc == 1 && (((unsigned long)task >> 6) & 1ul) != 0ul), 0)) return;\n'
         '    }\n'),
        ('static void car_draw(struct task *task)\n{\n',
         'static void car_draw(struct task *task)\n{\n'
         '    {\n'
         '        int zc = zfeat_mode(ZFEAT_CROWDS);\n'
         '        if (__builtin_expect(zc >= 2 || (zc == 1 && (((unsigned long)task >> 6) & 1ul) != 0ul), 0)) return;\n'
         '    }\n')],
    'modules/adv00/shadow.c': [
        ('void shadow_draw_person(Float radius)\n{\n',
         'extern int zfeat_mode(int id);\n'
         'void shadow_draw_person(Float radius)\n{\n'
         '    if (__builtin_expect(zfeat_mode(6) >= 1, 0)) return;\n')],
    'modules/adv02/shadow.c': [
        ('void mystic_ruins_shadow_draw_person(Float radius)\n{\n',
         'extern int zfeat_mode(int id);\n'
         'void mystic_ruins_shadow_draw_person(Float radius)\n{\n'
         '    if (__builtin_expect(zfeat_mode(6) >= 1, 0)) return;\n')],
    'modules/adv03/shadow.c': [
        ('void shadow_draw_person(Float radius)\n{\n',
         'extern int zfeat_mode(int id);\n'
         'void shadow_draw_person(Float radius)\n{\n'
         '    if (__builtin_expect(zfeat_mode(6) >= 1, 0)) return;\n')],
    'modules/adv02/windy.c': [
        ('#include <sg_xpt.h>\n',
         '#include <sg_xpt.h>\n#include "system/frame.h"\n#include "zfeat.h"\n'),
        ('void windy_leaf_2_step(struct task *task)\n{\n',
         'void windy_leaf_2_step(struct task *task)\n{\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_WEATHER) >= 2, 0)) { task_kill(task); return; }\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_WEATHER) == 1 && (zfeat_frame_seq & 1u) != 0u, 0)) return;\n'),
        ('void windy_debris_step(struct task *task)\n{\n',
         'void windy_debris_step(struct task *task)\n{\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_WEATHER) >= 2, 0)) { task_kill(task); return; }\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_WEATHER) == 1 && (zfeat_frame_seq & 1u) != 0u, 0)) return;\n')],
    'modules/adv0130/hall_lights.c': [
        ('#include <sg_xpt.h>\n',
         '#include <sg_xpt.h>\n#include "zfeat.h"\n'),
        ('static void hall_lights_draw(struct task *task)\n{\n',
         'static void hall_lights_draw(struct task *task)\n{\n'
         '    if (__builtin_expect(zfeat_mode(ZFEAT_FX_GLARE) >= 2, 0)) return;\n')],
}


def main():
    root, out = sys.argv[1], sys.argv[2]
    if os.environ.get('ZMOT') == 'exact':
        # animacao esqueletica como o original: sem os remendos de ponto fixo (zmotion.h)
        for f in ('sdk/ninja/njMotSrc.c', 'sdk/ninja/njMotLinkSrc.c', 'src/draw/pose.c', 'src/draw/action.c',
                  'src/draw/action_link.c'):
            PATCHES[f] = []
    # arquivos de desenho no sabor Dreamcast (game.mk DC_SET): os rótulos
    # __asm__("_nome") são do SHC (prefixo _); no ARM o símbolo C não tem
    for f in DC_SET:
        dst = os.path.join(out, f)
        src_text = open(os.path.join(root, f)).read()
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        text = re.sub(r'__asm__\("_([A-Za-z_])', r'__asm__("\1', src_text)
        for old, new in DC_PATCHES.get(f, []):
            if old not in text:
                sys.exit('remendo de %s não casa: o upstream mudou' % f)
            text = text.replace(old, new)
        open(dst, 'w').write(text)
    for f, edits in {'src/collision/polygon.c': [], 'src/system/frame.c': [], 'sdk/ninja/njSystem.c': [], 'src/main.c': [], 'src/system/timer.c': [], 'src/system/present.c': PRESENT_PROF, **PATCHES}.items():
        text = open(os.path.join(root, f), encoding='utf-8').read()
        if f == 'src/system/frame.c':
            # os esperas de vsync do jogo giram em frame_countdown: o decomp as
            # troca por native_vsync() (SITES de engine/tools/marks.py)
            sys.path.insert(0, os.path.join(root, 'engine', 'tools'))
            import marks
            edits = list(edits) + list(marks.SITES[f])
        if f == 'src/collision/polygon.c':
            # os guardas só-console, do lado enviado do jogo, como o slice nativo
            sys.path.insert(0, os.path.join(root, 'engine', 'tools'))
            import marks
            text = marks.console(f, text)
        for old, new in edits:
            if old not in text:
                sys.exit('remendo de %s não casa: o upstream mudou' % f)
            # um trecho que aparece várias vezes (as leituras do SUMMARY) troca em todas
            text = text.replace(old, new)
        dst = os.path.join(out, f)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        open(dst, 'w', encoding='utf-8').write(text)
        print(f)


if __name__ == '__main__':
    main()
