/* zhud.c — Profiler em tela (CPU + GPU + tasks + timeline 64 quadros) e log tprof.
 *
 * Modos (zprof_mode):
 *   0 = desligado (padrao: zero chamadas extras ao relogio/GL -> hash_ref IGUAL)
 *   1 = overlay completo (CPU + Top 6 tasks + GPU/GLES1 + timeline 64F + cargas)
 *   2 = barra compacta no topo (FPS + barras empilhadas CPU/GPU + timeline 64F)
 *
 * Ativacao sem recompilar:
 *   - Arquivo udata/prof.cfg ou prof.cfg contendo '1' ou '2' (adicione 'L', ex. "1L",
 *     para gravar tambem udata/tprof.log; sem 'L' emite apenas em DBGPRINTF para
 *     respeitar a cota de 64 KB de udata/ no Zeebo real)
 *   - Tecla '#' ou combo L + R + Esquerda por 1 s: alterna Profiler HUD
 *   - Tecla '*' ou combo L + R + Baixo por 3 s: abre o Menu de Configuracao do Port
 *   - Flag de compilacao FPSHUD=1 (define modo inicial 1)
 *
 * Renderizacao em 1 unica chamada glDrawArrays(GL_TRIANGLES) apos zstrip_flush(),
 * usando atlas procedural 128x64 (fonte 5x7 com contorno escuro + bloco branco
 * solido em (124,60)). 100% inteiro/ponto fixo s15.16: zero instrucoes VFP. */

#include "AEEStdLib.h"
#include "zstrip.h"
#include "ztexpack.h"

#ifndef Z_FPSHUD
#define Z_FPSHUD 0
#endif

int zprof_mode = Z_FPSHUD ? 1 : 0;
static int zprof_file_log;
struct zprof_snap zp_acc;

void zlog(const char *what, const char *name, int value);
void zlogd(const char *what, const char *name, int value);

/* Simbolos fracos do jogo para contexto de cena e classificacao de tasks raiz */
extern char __module_start__[] __attribute__((weak));
extern int game_mode __attribute__((weak));
extern short stage_current __attribute__((weak));
extern short act_current __attribute__((weak));
extern unsigned short character_current __attribute__((weak));
extern unsigned char demo_playing __attribute__((weak));
extern int demo_event __attribute__((weak));
extern int zdraw_pct __attribute__((weak));
extern unsigned zdraw_land_sum __attribute__((weak));
extern unsigned zdraw_land_n __attribute__((weak));
extern unsigned zlive_morph_rebuilds(void) __attribute__((weak));

/* Tasks globais conhecidas do 1st_read (nomes diretos na tela) */
extern void sonic_step(void) __attribute__((weak));
extern void tails_step(void) __attribute__((weak));
extern void knuckles_step(void) __attribute__((weak));
extern void amy_step(void) __attribute__((weak));
extern void e102_step(void) __attribute__((weak));
extern void big_step(void) __attribute__((weak));
extern void world_land_step(void) __attribute__((weak));
extern void ring_step(void) __attribute__((weak));
extern void ring_group_step(void) __attribute__((weak));
extern void spring_step(void) __attribute__((weak));
extern void dash_panel_step(void) __attribute__((weak));
extern void event_actor_step(void) __attribute__((weak));
extern void event_motions_draw(void) __attribute__((weak));
extern void event_camera_step(void) __attribute__((weak));
extern void event_mouth_step(void) __attribute__((weak));
extern void hud_draw(void) __attribute__((weak));
extern void time_step(void) __attribute__((weak));
extern void score_step(void) __attribute__((weak));
extern void press_start_step(void) __attribute__((weak));
extern void pause_draw(void) __attribute__((weak));
extern void shadow_draw(void) __attribute__((weak));
extern void sprite_step(void) __attribute__((weak));
extern void sprite_play_step(void) __attribute__((weak));
extern void title_step(void) __attribute__((weak));
extern void advertise_step(void) __attribute__((weak));

/* Ancoras de diretorio em sa1g.elf para classificar tasks static por subsistema */
extern void animal_create(void) __attribute__((weak));
extern void camera_start_battle(void) __attribute__((weak));
extern void chao_get_records(void) __attribute__((weak));
extern void chaos_list_nodes(void) __attribute__((weak));
extern void collision_set_radius(void) __attribute__((weak));
extern void debug_name_frame(void) __attribute__((weak));
extern void draw_action(void) __attribute__((weak));
extern void beam_create(void) __attribute__((weak));
extern void amenbo_start(void) __attribute__((weak));
extern void event_alloc(void) __attribute__((weak));
extern void hud_draw_board_score(void) __attribute__((weak));
extern void balloon_step(void) __attribute__((weak));
extern void path_curve_sample(void) __attribute__((weak));
extern void logo_start(void) __attribute__((weak));
extern void card_progress(void) __attribute__((weak));
extern void music_start_later(void) __attribute__((weak));
extern void act_change(void) __attribute__((weak));
extern void njb_relocate(void) __attribute__((weak));
extern void vmu_clear(void) __attribute__((weak));

/* --- Rastreamento de overlays de codigo ativos (.ovlc_*) --- */
#define ZP_OVL_SLOTS 8
static struct {
    unsigned long base;
    unsigned int size;
    char name[12];
} zp_ovl[ZP_OVL_SLOTS];
static char zp_last_ovl[12] = "boot";
static int zp_ovl_dirty;

void zprof_ovl_set_code(const void *base, unsigned size, const char *low_name)
{
    unsigned long b = (unsigned long)base;
    int i, k = -1;

    if (b == 0 || size == 0 || low_name == 0) {
        return;
    }
    for (i = 0; i < ZP_OVL_SLOTS; i++) {
        if (zp_ovl[i].base == b) {
            k = i;
            break;
        }
        if (zp_ovl[i].base == 0 && k < 0) {
            k = i;
        }
    }
    if (k < 0) {
        k = 0;
    }
    zp_ovl[k].base = b;
    zp_ovl[k].size = size;
    for (i = 0; i < 11 && low_name[i] != 0; i++) {
        zp_ovl[k].name[i] = low_name[i];
        zp_last_ovl[i] = low_name[i];
    }
    zp_ovl[k].name[i] = 0;
    zp_last_ovl[i] = 0;
    zp_ovl_dirty = 1;
}

/* --- Tabela hash aberta para tasks raiz (fn, is_draw) --- */
#define ZP_TASK_CAP 256 /* potencia de 2 */
struct zp_task_ent {
    unsigned long key; /* fn | is_draw */
    void *fn;
    unsigned char is_draw;
    unsigned int hud_incl_ms, hud_self_ms, hud_calls;
    unsigned int log_incl_ms, log_self_ms, log_calls;
};
static struct zp_task_ent zp_tasks[ZP_TASK_CAP];
static void *zp_cur_fn;
static int zp_cur_draw;
static unsigned zp_cur_t0;
static unsigned zp_cur_sub0;

static unsigned zp_nested_ms(void)
{
    return zp_acc.cpu_zlive_ms + zp_acc.gpu_opq3d_ms + zp_acc.gpu_opq2d_ms +
           zp_acc.cpu_io_ms + zp_acc.gpu_tex_ms + zp_acc.cpu_audio_ms + zp_acc.cpu_fmv_ms;
}

void zprof_task_begin(void *fn, int is_draw)
{
    zp_cur_fn = fn;
    zp_cur_draw = is_draw != 0;
    zp_cur_sub0 = zp_nested_ms();
    zp_cur_t0 = zprof_clock_ms();
}

void zprof_task_end(int is_draw)
{
    unsigned now = zprof_clock_ms();
    unsigned dt = now - zp_cur_t0;
    unsigned sub_dt = zp_nested_ms() - zp_cur_sub0;
    unsigned self_dt = dt > sub_dt ? (dt - sub_dt) : 0u;
    unsigned long key;
    unsigned h, probe;

    if (zp_cur_fn == 0) {
        return;
    }
    is_draw = is_draw != 0;
    if (is_draw) {
        zp_acc.cpu_draw_ms += self_dt;
    } else {
        zp_acc.cpu_step_ms += self_dt;
    }
    key = ((unsigned long)zp_cur_fn & ~1ul) | (unsigned long)is_draw;
    h = (unsigned)((key * 2654435761ul) >> 24) & (ZP_TASK_CAP - 1u);
    for (probe = 0; probe < 32u; probe++) {
        struct zp_task_ent *e = &zp_tasks[(h + probe) & (ZP_TASK_CAP - 1u)];

        if (e->key == key || e->key == 0) {
            e->key = key;
            e->fn = zp_cur_fn;
            e->is_draw = (unsigned char)is_draw;
            e->hud_incl_ms += dt;
            e->hud_self_ms += self_dt;
            e->hud_calls++;
            e->log_incl_ms += dt;
            e->log_self_ms += self_dt;
            e->log_calls++;
            break;
        }
    }
    zp_cur_fn = 0;
}

/* --- Historico circular de 64 quadros (para o histograma empilhado) --- */
#define HIST_N 64
static struct {
    unsigned char cpu_ms;
    unsigned char gpu_ms;
    unsigned char swap_ms;
} zp_hist[HIST_N];
static unsigned zp_hist_wr;
static unsigned zp_vs2_hud, zp_vs3_hud, zp_vs4_hud;
static unsigned zp_vs2_log, zp_vs3_log, zp_vs4_log;
static unsigned zp_peak_work_hud, zp_peak_work_log;

void zhud_note_frame(unsigned work_ms, unsigned cpu_ms, unsigned gpu_sub_ms, unsigned swap_ms)
{
    unsigned period = work_ms + swap_ms;
    unsigned idx = zp_hist_wr++ & (HIST_N - 1u);

    zp_hist[idx].cpu_ms = (unsigned char)(cpu_ms > 200u ? 200u : cpu_ms);
    zp_hist[idx].gpu_ms = (unsigned char)(gpu_sub_ms > 200u ? 200u : gpu_sub_ms);
    zp_hist[idx].swap_ms = (unsigned char)(swap_ms > 200u ? 200u : swap_ms);
    if (work_ms > zp_peak_work_hud) {
        zp_peak_work_hud = work_ms;
    }
    if (work_ms > zp_peak_work_log) {
        zp_peak_work_log = work_ms;
    }
    if (period <= 41u) {
        zp_vs2_hud++;
        zp_vs2_log++;
    } else if (period <= 58u) {
        zp_vs3_hud++;
        zp_vs3_log++;
    } else {
        zp_vs4_hud++;
        zp_vs4_log++;
    }
}

/* --- Formatacao leve sem stdio --- */
static char *ps(char *d, char *end, const char *s)
{
    while (*s != 0 && d < end) {
        *d++ = *s++;
    }
    return d;
}

static char *pu(char *d, char *end, unsigned v)
{
    char t[12];
    int n = 0;

    do {
        t[n++] = (char)('0' + (v % 10u));
        v /= 10u;
    } while (v != 0);
    while (n > 0 && d < end) {
        *d++ = t[--n];
    }
    return d;
}

static char *pu_pad(char *d, char *end, unsigned v, int width)
{
    char t[12];
    int n = 0;

    do {
        t[n++] = (char)('0' + (v % 10u));
        v /= 10u;
    } while (v != 0);
    while (width > n && d < end) {
        *d++ = ' ';
        width--;
    }
    while (n > 0 && d < end) {
        *d++ = t[--n];
    }
    return d;
}

/* decimos: 348 -> "34.8" */
static char *ptenths(char *d, char *end, unsigned tenths, int width_int)
{
    d = pu_pad(d, end, tenths / 10u, width_int);
    if (d < end) {
        *d++ = '.';
    }
    if (d < end) {
        *d++ = (char)('0' + (tenths % 10u));
    }
    return d;
}

static char *phex(char *d, char *end, unsigned v, int digits)
{
    static const char hx[] = "0123456789ABCDEF";
    int sh;

    for (sh = (digits - 1) * 4; sh >= 0 && d < end; sh -= 4) {
        *d++ = hx[(v >> sh) & 15u];
    }
    return d;
}

/* --- Resolucao de nomes de funcoes em tempo real (tela + log) --- */
static void resolve_task_name(void *fn, char *out, int cap, char *log_id, int log_cap)
{
    unsigned long a = (unsigned long)fn;
    unsigned long mod0 = (unsigned long)&__module_start__;
    char *d = out, *end = out + cap - 1;
    char *ld = log_id, *lend = log_id + log_cap - 1;
    int i;

    static const struct {
        void (*sym)(void);
        const char *label;
    } exact[] = {
        {sonic_step,         "SONIC_STEP"},
        {tails_step,         "TAILS_STEP"},
        {knuckles_step,      "KNUCK_STEP"},
        {amy_step,           "AMY_STEP"},
        {e102_step,          "E102_STEP"},
        {big_step,           "BIG_STEP"},
        {world_land_step,    "WORLD_LAND"},
        {ring_step,          "RING_STEP"},
        {ring_group_step,    "RING_GROUP"},
        {spring_step,        "SPRING_STEP"},
        {dash_panel_step,    "DASH_PANEL"},
        {event_actor_step,   "EVT_ACTOR"},
        {event_motions_draw, "EVT_MOTION"},
        {event_camera_step,  "EVT_CAMERA"},
        {event_mouth_step,   "EVT_MOUTH"},
        {hud_draw,           "HUD_DRAW"},
        {time_step,          "HUD_TIME"},
        {score_step,         "HUD_SCORE"},
        {press_start_step,   "PRESS_START"},
        {pause_draw,         "PAUSE_DRAW"},
        {shadow_draw,        "SHADOW_DRW"},
        {sprite_step,        "SPRITE_STP"},
        {sprite_play_step,   "SPR_PLAY"},
        {title_step,         "TITLE_STEP"},
        {advertise_step,     "ADVERTISE"},
    };
    static const struct {
        void (*sym)(void);
        const char *cat;
    } spans[] = {
        {advertise_step,      "ADV"},
        {animal_create,       "ANM"},
        {camera_start_battle, "CAM"},
        {chao_get_records,    "CHO"},
        {chaos_list_nodes,    "CHS"},
        {collision_set_radius,"COL"},
        {debug_name_frame,    "DBG"},
        {draw_action,         "DRW"},
        {beam_create,         "EFX"},
        {amenbo_start,        "ENM"},
        {event_alloc,         "EVT"},
        {hud_draw_board_score,"HUD"},
        {balloon_step,        "OBJ"},
        {path_curve_sample,   "PTH"},
        {amy_step,            "PLR"},
        {logo_start,          "PRG"},
        {card_progress,       "SAV"},
        {music_start_later,   "SND"},
        {act_change,          "STG"},
        {njb_relocate,        "SYS"},
        {vmu_clear,           "VMU"},
    };

    /* 1. Overlays dinamicos (.ovlc_*) */
    for (i = 0; i < ZP_OVL_SLOTS; i++) {
        if (zp_ovl[i].base != 0 && a >= zp_ovl[i].base && a < zp_ovl[i].base + zp_ovl[i].size) {
            unsigned off = (unsigned)(a - zp_ovl[i].base);

            d = ps(d, end, zp_ovl[i].name);
            if (d < end) *d++ = '+';
            d = phex(d, end, off, 4);
            *d = 0;

            ld = ps(ld, lend, "ovl:");
            ld = ps(ld, lend, zp_ovl[i].name);
            if (ld < lend) *ld++ = '+';
            ld = phex(ld, lend, off, 5);
            *ld = 0;
            return;
        }
    }

    /* ID de log para simbolos residentes em sa1g.elf */
    if (mod0 != 0 && a >= mod0 && a - mod0 < 0x02000000ul) {
        ld = ps(ld, lend, "elf+0x");
        ld = phex(ld, lend, (unsigned)(a - mod0), 6);
        *ld = 0;
    } else {
        ld = ps(ld, lend, "raw+0x");
        ld = phex(ld, lend, (unsigned)a, 8);
        *ld = 0;
    }

    /* 2. Tasks globais com nome exato */
    for (i = 0; i < (int)(sizeof exact / sizeof exact[0]); i++) {
        if (exact[i].sym != 0 && (unsigned long)exact[i].sym == a) {
            d = ps(d, end, exact[i].label);
            *d = 0;
            return;
        }
    }

    /* 3. Classificacao por faixa de subsistema (ancora mais proxima <= a) */
    {
        unsigned long best_base = 0;
        const char *best_cat = 0;

        for (i = 0; i < (int)(sizeof spans / sizeof spans[0]); i++) {
            unsigned long sb = (unsigned long)spans[i].sym;

            if (sb != 0 && sb <= a && sb >= best_base && (a - sb) < 0x90000ul) {
                best_base = sb;
                best_cat = spans[i].cat;
            }
        }
        if (best_cat != 0) {
            d = ps(d, end, best_cat);
            if (d < end) *d++ = '+';
            d = phex(d, end, (unsigned)(a - best_base), 4);
            *d = 0;
            return;
        }
    }

    if (mod0 != 0 && a >= mod0) {
        d = ps(d, end, "ELF+");
        d = phex(d, end, (unsigned)(a - mod0), 5);
    } else {
        d = phex(d, end, (unsigned)a, 8);
    }
    *d = 0;
}

/* --- Fonte 5x7 ASCII (0x20..0x5F) + atlas 128x64 com contorno escuro --- */
static const unsigned char font5x7[64][7] = {
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00}, /* ' ' */
    {0x04,0x04,0x04,0x04,0x04,0x00,0x04}, /* '!' */
    {0x0A,0x0A,0x00,0x00,0x00,0x00,0x00}, /* '"' */
    {0x0A,0x1F,0x0A,0x0A,0x1F,0x0A,0x00}, /* '#' */
    {0x04,0x0F,0x14,0x0E,0x05,0x1E,0x04}, /* '$' */
    {0x19,0x19,0x02,0x04,0x08,0x13,0x13}, /* '%' */
    {0x0C,0x12,0x14,0x08,0x15,0x12,0x0D}, /* '&' */
    {0x04,0x04,0x00,0x00,0x00,0x00,0x00}, /* '\'' */
    {0x02,0x04,0x08,0x08,0x08,0x04,0x02}, /* '(' */
    {0x08,0x04,0x02,0x02,0x02,0x04,0x08}, /* ')' */
    {0x00,0x04,0x15,0x0E,0x15,0x04,0x00}, /* '*' */
    {0x00,0x04,0x04,0x1F,0x04,0x04,0x00}, /* '+' */
    {0x00,0x00,0x00,0x00,0x04,0x04,0x08}, /* ',' */
    {0x00,0x00,0x00,0x1F,0x00,0x00,0x00}, /* '-' */
    {0x00,0x00,0x00,0x00,0x00,0x06,0x06}, /* '.' */
    {0x01,0x02,0x02,0x04,0x08,0x08,0x10}, /* '/' */
    {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, /* '0' */
    {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, /* '1' */
    {0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}, /* '2' */
    {0x1F,0x02,0x04,0x06,0x01,0x11,0x0E}, /* '3' */
    {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, /* '4' */
    {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}, /* '5' */
    {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, /* '6' */
    {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, /* '7' */
    {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, /* '8' */
    {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}, /* '9' */
    {0x00,0x06,0x06,0x00,0x06,0x06,0x00}, /* ':' */
    {0x00,0x04,0x00,0x00,0x04,0x04,0x08}, /* ';' */
    {0x02,0x04,0x08,0x10,0x08,0x04,0x02}, /* '<' */
    {0x00,0x00,0x1F,0x00,0x1F,0x00,0x00}, /* '=' */
    {0x08,0x04,0x02,0x01,0x02,0x04,0x08}, /* '>' */
    {0x0E,0x11,0x01,0x02,0x04,0x00,0x04}, /* '?' */
    {0x0E,0x11,0x17,0x15,0x17,0x10,0x0E}, /* '@' */
    {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, /* 'A' */
    {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}, /* 'B' */
    {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, /* 'C' */
    {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}, /* 'D' */
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, /* 'E' */
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}, /* 'F' */
    {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, /* 'G' */
    {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}, /* 'H' */
    {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, /* 'I' */
    {0x07,0x02,0x02,0x02,0x02,0x12,0x0C}, /* 'J' */
    {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, /* 'K' */
    {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}, /* 'L' */
    {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, /* 'M' */
    {0x11,0x19,0x15,0x13,0x11,0x11,0x11}, /* 'N' */
    {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, /* 'O' */
    {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}, /* 'P' */
    {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, /* 'Q' */
    {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}, /* 'R' */
    {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, /* 'S' */
    {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}, /* 'T' */
    {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, /* 'U' */
    {0x11,0x11,0x11,0x11,0x0A,0x0A,0x04}, /* 'V' */
    {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}, /* 'W' */
    {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}, /* 'X' */
    {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}, /* 'Y' */
    {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}, /* 'Z' */
    {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E}, /* '[' */
    {0x04,0x04,0x04,0x04,0x04,0x04,0x04}, /* '\\' -> '|' */
    {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E}, /* ']' */
    {0x04,0x0A,0x11,0x00,0x00,0x00,0x00}, /* '^' */
    {0x00,0x00,0x00,0x00,0x00,0x00,0x1F}, /* '_' */
};

static unsigned hud_atlas_tex;

static unsigned ensure_atlas(void)
{
    unsigned cur = zstrip_hud_tex_current();
    unsigned char *px;
    int gi, r, c, dx, dy, x, y;

    if (cur != 0) {
        hud_atlas_tex = cur;
        return cur;
    }
    px = (unsigned char *)MALLOC(128u * 64u * 4u);
    if (px == 0) {
        return 0;
    }
    MEMSET(px, 0, 128u * 64u * 4u);
    for (gi = 0; gi < 64; gi++) {
        int gx = (gi & 15) * 8;
        int gy = (gi >> 4) * 8;

        /* sombra/contorno 1px dentro da celula 8x8 */
        for (r = 0; r < 7; r++) {
            unsigned char bits = font5x7[gi][r];

            for (c = 0; c < 5; c++) {
                if (!(bits & (1u << (4 - c)))) {
                    continue;
                }
                for (dy = 0; dy <= 1; dy++) {
                    for (dx = -1; dx <= 1; dx++) {
                        int xx = gx + 1 + c + dx;
                        int yy = gy + r + dy;

                        if (xx >= gx && xx < gx + 8 && yy >= gy && yy < gy + 8) {
                            unsigned char *p = &px[(yy * 128 + xx) * 4];

                            p[0] = 0;
                            p[1] = 0;
                            p[2] = 0;
                            p[3] = 220;
                        }
                    }
                }
            }
        }
        /* corpo branco do glifo (tingido pelo rgba do vertice) */
        for (r = 0; r < 7; r++) {
            unsigned char bits = font5x7[gi][r];

            for (c = 0; c < 5; c++) {
                if (bits & (1u << (4 - c))) {
                    unsigned char *p = &px[((gy + r) * 128 + (gx + 1 + c)) * 4];

                    p[0] = 255;
                    p[1] = 255;
                    p[2] = 255;
                    p[3] = 255;
                }
            }
        }
    }
    /* bloco solido branco 8x8 em (120..127, 56..63) para barras e fundos */
    for (y = 56; y < 64; y++) {
        for (x = 120; x < 128; x++) {
            unsigned char *p = &px[(y * 128 + x) * 4];

            p[0] = 255;
            p[1] = 255;
            p[2] = 255;
            p[3] = 255;
        }
    }
    hud_atlas_tex = zstrip_hud_tex_create(px, 128, 64);
    FREE(px);
    return hud_atlas_tex;
}

/* --- Acumulador de lote 2D unico (GL_TRIANGLES, s15.16) --- */
#define HUD_MAX_VERTS 7200
static int hud_xy[HUD_MAX_VERTS * 2];
static short hud_uv[HUD_MAX_VERTS * 2];
static unsigned char hud_rgba[HUD_MAX_VERTS * 4];
static int hud_nv;

static void emit_quad_uv(int x0, int y0, int w, int h,
                         int u0, int v0, int u1, int v1, unsigned argb)
{
    int i, x1 = x0 + w, y1 = y0 + h;
    unsigned char r = (unsigned char)(argb >> 16);
    unsigned char g = (unsigned char)(argb >> 8);
    unsigned char b = (unsigned char)argb;
    unsigned char a = (unsigned char)(argb >> 24);
    int vx[6], vy[6];
    short uu[6], vv[6];

    if (w <= 0 || h <= 0 || hud_nv + 6 > HUD_MAX_VERTS) {
        return;
    }
    vx[0] = x0; vy[0] = y0; uu[0] = (short)u0; vv[0] = (short)v0;
    vx[1] = x0; vy[1] = y1; uu[1] = (short)u0; vv[1] = (short)v1;
    vx[2] = x1; vy[2] = y0; uu[2] = (short)u1; vv[2] = (short)v0;
    vx[3] = x1; vy[3] = y0; uu[3] = (short)u1; vv[3] = (short)v0;
    vx[4] = x0; vy[4] = y1; uu[4] = (short)u0; vv[4] = (short)v1;
    vx[5] = x1; vy[5] = y1; uu[5] = (short)u1; vv[5] = (short)v1;
    for (i = 0; i < 6; i++) {
        int at = hud_nv + i;

        hud_xy[at * 2 + 0] = vx[i] << 16;
        hud_xy[at * 2 + 1] = vy[i] << 16;
        hud_uv[at * 2 + 0] = uu[i];
        hud_uv[at * 2 + 1] = vv[i];
        hud_rgba[at * 4 + 0] = r;
        hud_rgba[at * 4 + 1] = g;
        hud_rgba[at * 4 + 2] = b;
        hud_rgba[at * 4 + 3] = a;
    }
    hud_nv += 6;
}

static void fill_rect(int x, int y, int w, int h, unsigned argb)
{
    emit_quad_uv(x, y, w, h, 124, 60, 124, 60, argb);
}

static void draw_str(int x, int y, const char *s, unsigned argb)
{
    for (; *s != 0; s++, x += 6) {
        unsigned char c = (unsigned char)*s;
        int gi, u0, v0;

        if (c == ' ') {
            continue;
        }
        if (c >= 'a' && c <= 'z') {
            c = (unsigned char)(c - 32);
        } else if (c == '|') {
            c = '\\';
        }
        if (c < 0x20 || c > 0x5f) {
            c = '?';
        }
        gi = (int)(c - 0x20);
        u0 = (gi & 15) * 8;
        v0 = (gi >> 4) * 8;
        emit_quad_uv(x, y, 7, 8, u0, v0, u0 + 7, v0 + 8, argb);
    }
}

static void draw_hbar(int x, int y, int w, int h, unsigned val, unsigned maxv, unsigned argb)
{
    int fw;

    fill_rect(x, y, w, h, 0x90182232u);
    if (maxv == 0) {
        return;
    }
    if (val > maxv) {
        val = maxv;
    }
    fw = (int)((val * (unsigned)w) / maxv);
    if (fw == 0 && val > 0) {
        fw = 1;
    }
    if (fw > 0) {
        fill_rect(x, y, fw, h, argb);
    }
}

/* --- Estado amostrado por segundo (HUD) e por janela de 4s/cena (log tprof) --- */
struct top_row {
    void *fn;
    unsigned char is_draw;
    unsigned incl_t10; /* decimos de ms/quadro */
    unsigned self_t10;
    unsigned calls_pf;
    char label[16];
};

static struct {
    unsigned fps_t10;
    unsigned work_t10, peak_ms;
    unsigned vs2, vs3, vs4;
    unsigned cpu_total_t10, step_t10, draw_t10, zlive_t10, sort_t10, ioaud_t10, fmv_t10;
    unsigned gpu_sub_t10, opq3d_t10, trn_t10, opq2d_t10, tex_t10, swap_t10;
    unsigned d3d_pf, d2d_pf, dtrn_pf;
    unsigned v3d_pf, v2d_pf, vtrn_pf, tstrips_pf;
    unsigned binds_pf, uniq_tex, live_tex;
    unsigned morph_pf, land_pf;
    struct top_row top[6];
    int top_n;
    int valid;
} hud_st;

static struct zprof_snap hud_prev_snap, log_prev_snap;
static unsigned hud_since_ms, hud_frames, hud_prev_morph;
static unsigned log_since_ms, log_frames, log_prev_morph;
static int log_last_mode = -1, log_last_stage = -1, log_last_act = -1, log_last_ev = -99;

static const char *char_short(int ch)
{
    static const char *const n[8] = {"SON", "EGG", "TLS", "KNK", "TIK", "AMY", "E102", "BIG"};

    return (ch >= 0 && ch < 8) ? n[ch] : "---";
}

static const char *mode_short(int m)
{
    switch (m) {
    case 4:  return "ACT";
    case 5:  return "ADV";
    case 9:  return "EVT";
    case 10:
    case 11: return "MNU";
    case 12: return "TTL";
    case 17: return "LGO";
    case 18: return "END";
    case 20: return "FMV";
    default: return "SYS";
    }
}

static void emit_tprof_line(char *line)
{
    int len = 0;

    DBGPRINTF("%s", line);
    if (!zprof_file_log) {
        return;
    }
    while (line[len] != 0) {
        len++;
    }
    line[len] = '\n';
    (void)zfile_append("udata/tprof.log", line, len + 1);
    line[len] = 0;
}

/* Emite resumo estruturado da janela de 4s (ou troca de cena) em DBGPRINTF e udata/tprof.log */
static void flush_tprof_log(unsigned now_ms, const char *reason, unsigned free_kb)
{
    unsigned dt_win = now_ms - log_since_ms;
    unsigned nf = log_frames ? log_frames : 1u;
    unsigned morph_now = zlive_morph_rebuilds != 0 ? zlive_morph_rebuilds() : 0u;
    struct zprof_snap d;
    char line[256], *p, *e = line + sizeof line - 1;
    int k, n;

    if (log_frames == 0 || dt_win == 0) {
        log_since_ms = now_ms;
        log_prev_snap = zp_acc;
        log_prev_morph = morph_now;
        zp_ovl_dirty = 0;
        return;
    }
    d.cpu_game_ms  = zp_acc.cpu_game_ms  - log_prev_snap.cpu_game_ms;
    d.cpu_step_ms  = zp_acc.cpu_step_ms  - log_prev_snap.cpu_step_ms;
    d.cpu_draw_ms  = zp_acc.cpu_draw_ms  - log_prev_snap.cpu_draw_ms;
    d.cpu_zlive_ms = zp_acc.cpu_zlive_ms - log_prev_snap.cpu_zlive_ms;
    d.cpu_sort_ms  = zp_acc.cpu_sort_ms  - log_prev_snap.cpu_sort_ms;
    d.cpu_io_ms    = zp_acc.cpu_io_ms    - log_prev_snap.cpu_io_ms;
    d.cpu_audio_ms = zp_acc.cpu_audio_ms - log_prev_snap.cpu_audio_ms;
    d.cpu_fmv_ms   = zp_acc.cpu_fmv_ms   - log_prev_snap.cpu_fmv_ms;
    d.gpu_opq3d_ms = zp_acc.gpu_opq3d_ms - log_prev_snap.gpu_opq3d_ms;
    d.gpu_opq2d_ms = zp_acc.gpu_opq2d_ms - log_prev_snap.gpu_opq2d_ms;
    d.gpu_trn_ms   = zp_acc.gpu_trn_ms   - log_prev_snap.gpu_trn_ms;
    d.gpu_tex_ms   = zp_acc.gpu_tex_ms   - log_prev_snap.gpu_tex_ms;
    d.gpu_swap_ms  = zp_acc.gpu_swap_ms  - log_prev_snap.gpu_swap_ms;
    d.draws_3d     = zp_acc.draws_3d     - log_prev_snap.draws_3d;
    d.draws_2d     = zp_acc.draws_2d     - log_prev_snap.draws_2d;
    d.draws_trn    = zp_acc.draws_trn    - log_prev_snap.draws_trn;
    d.verts_3d     = zp_acc.verts_3d     - log_prev_snap.verts_3d;
    d.verts_2d     = zp_acc.verts_2d     - log_prev_snap.verts_2d;
    d.verts_trn    = zp_acc.verts_trn    - log_prev_snap.verts_trn;
    d.tstrips_cnt  = zp_acc.tstrips_cnt  - log_prev_snap.tstrips_cnt;

    p = ps(line, e, "sa1z: tprof_win why=");
    p = ps(p, e, reason);
    p = ps(p, e, " t="); p = pu(p, e, now_ms);
    p = ps(p, e, " win="); p = pu(p, e, dt_win);
    p = ps(p, e, " f="); p = pu(p, e, log_frames);
    p = ps(p, e, " mode="); p = pu(p, e, (unsigned)(log_last_mode < 0 ? 0 : log_last_mode));
    p = ps(p, e, " stg="); p = pu(p, e, (unsigned)(log_last_stage < 0 ? 99 : log_last_stage));
    p = ps(p, e, "-"); p = pu(p, e, (unsigned)(log_last_act < 0 ? 0 : log_last_act));
    p = ps(p, e, " ev="); p = pu(p, e, (unsigned)(log_last_ev < 0 ? 0 : log_last_ev));
    p = ps(p, e, " ovl="); p = ps(p, e, zp_last_ovl);
    p = ps(p, e, " vs="); p = pu(p, e, zp_vs2_log);
    p = ps(p, e, "/"); p = pu(p, e, zp_vs3_log);
    p = ps(p, e, "/"); p = pu(p, e, zp_vs4_log);
    p = ps(p, e, " pk="); p = pu(p, e, zp_peak_work_log);
    p = ps(p, e, " cpu="); p = pu(p, e, d.cpu_step_ms);
    p = ps(p, e, ","); p = pu(p, e, d.cpu_draw_ms);
    p = ps(p, e, ","); p = pu(p, e, d.cpu_zlive_ms);
    p = ps(p, e, ","); p = pu(p, e, d.cpu_sort_ms);
    p = ps(p, e, ","); p = pu(p, e, d.cpu_io_ms);
    p = ps(p, e, ","); p = pu(p, e, d.cpu_audio_ms);
    p = ps(p, e, ","); p = pu(p, e, d.cpu_fmv_ms);
    p = ps(p, e, " gpu="); p = pu(p, e, d.gpu_opq3d_ms);
    p = ps(p, e, ","); p = pu(p, e, d.gpu_opq2d_ms);
    p = ps(p, e, ","); p = pu(p, e, d.gpu_trn_ms);
    p = ps(p, e, ","); p = pu(p, e, d.gpu_tex_ms);
    p = ps(p, e, ","); p = pu(p, e, d.gpu_swap_ms);
    p = ps(p, e, " drw="); p = pu(p, e, d.draws_3d / nf);
    p = ps(p, e, ","); p = pu(p, e, d.draws_2d / nf);
    p = ps(p, e, ","); p = pu(p, e, d.draws_trn / nf);
    p = ps(p, e, " vrt="); p = pu(p, e, d.verts_3d / nf);
    p = ps(p, e, ","); p = pu(p, e, d.verts_trn / nf);
    p = ps(p, e, " mc="); p = pu(p, e, (morph_now - log_prev_morph) / nf);
    p = ps(p, e, " ram="); p = pu(p, e, free_kb);
    *p = 0;
    emit_tprof_line(line);

    /* Top 8 tasks mais custosas nesta janela (com simbolo ELF/OVL exato) */
    for (n = 0; n < 8; n++) {
        unsigned best = 0;
        int bi = -1;
        char sname[20], lid[32];

        for (k = 0; k < ZP_TASK_CAP; k++) {
            if (zp_tasks[k].key != 0 && zp_tasks[k].log_incl_ms > best) {
                best = zp_tasks[k].log_incl_ms;
                bi = k;
            }
        }
        if (bi < 0 || best == 0) {
            break;
        }
        resolve_task_name(zp_tasks[bi].fn, sname, sizeof sname, lid, sizeof lid);
        p = ps(line, e, "sa1z: tprof_tsk rank=");
        p = pu(p, e, (unsigned)(n + 1));
        p = ps(p, e, zp_tasks[bi].is_draw ? " kind=D sym=" : " kind=S sym=");
        p = ps(p, e, lid);
        p = ps(p, e, " ui="); p = ps(p, e, sname);
        p = ps(p, e, " incl="); p = pu(p, e, zp_tasks[bi].log_incl_ms);
        p = ps(p, e, " self="); p = pu(p, e, zp_tasks[bi].log_self_ms);
        p = ps(p, e, " calls="); p = pu(p, e, zp_tasks[bi].log_calls);
        p = ps(p, e, " stg="); p = pu(p, e, (unsigned)(log_last_stage < 0 ? 99 : log_last_stage));
        p = ps(p, e, "-"); p = pu(p, e, (unsigned)(log_last_act < 0 ? 0 : log_last_act));
        p = ps(p, e, " ovl="); p = ps(p, e, zp_last_ovl);
        *p = 0;
        emit_tprof_line(line);
        zp_tasks[bi].log_incl_ms = 0;
        zp_tasks[bi].log_self_ms = 0;
        zp_tasks[bi].log_calls = 0;
    }
    for (k = 0; k < ZP_TASK_CAP; k++) {
        zp_tasks[k].log_incl_ms = 0;
        zp_tasks[k].log_self_ms = 0;
        zp_tasks[k].log_calls = 0;
    }
    log_prev_snap = zp_acc;
    log_prev_morph = morph_now;
    log_since_ms = now_ms;
    log_frames = 0;
    zp_vs2_log = zp_vs3_log = zp_vs4_log = 0;
    zp_peak_work_log = 0;
    zp_ovl_dirty = 0;
}

static void update_hud_window(unsigned now_ms)
{
    unsigned win = now_ms - hud_since_ms;
    unsigned nf = hud_frames ? hud_frames : 1u;
    unsigned morph_now = zlive_morph_rebuilds != 0 ? zlive_morph_rebuilds() : 0u;
    unsigned binds = 0, uniq = 0;
    struct zprof_snap d;
    int i, k;

    d.cpu_game_ms  = zp_acc.cpu_game_ms  - hud_prev_snap.cpu_game_ms;
    d.cpu_step_ms  = zp_acc.cpu_step_ms  - hud_prev_snap.cpu_step_ms;
    d.cpu_draw_ms  = zp_acc.cpu_draw_ms  - hud_prev_snap.cpu_draw_ms;
    d.cpu_zlive_ms = zp_acc.cpu_zlive_ms - hud_prev_snap.cpu_zlive_ms;
    d.cpu_sort_ms  = zp_acc.cpu_sort_ms  - hud_prev_snap.cpu_sort_ms;
    d.cpu_io_ms    = zp_acc.cpu_io_ms    - hud_prev_snap.cpu_io_ms;
    d.cpu_audio_ms = zp_acc.cpu_audio_ms - hud_prev_snap.cpu_audio_ms;
    d.cpu_fmv_ms   = zp_acc.cpu_fmv_ms   - hud_prev_snap.cpu_fmv_ms;
    d.gpu_opq3d_ms = zp_acc.gpu_opq3d_ms - hud_prev_snap.gpu_opq3d_ms;
    d.gpu_opq2d_ms = zp_acc.gpu_opq2d_ms - hud_prev_snap.gpu_opq2d_ms;
    d.gpu_trn_ms   = zp_acc.gpu_trn_ms   - hud_prev_snap.gpu_trn_ms;
    d.gpu_tex_ms   = zp_acc.gpu_tex_ms   - hud_prev_snap.gpu_tex_ms;
    d.gpu_swap_ms  = zp_acc.gpu_swap_ms  - hud_prev_snap.gpu_swap_ms;

    hud_st.fps_t10 = win ? (hud_frames * 10000u) / win : 0u;
    hud_st.step_t10  = (d.cpu_step_ms * 10u) / nf;
    hud_st.draw_t10  = (d.cpu_draw_ms * 10u) / nf;
    hud_st.zlive_t10 = (d.cpu_zlive_ms * 10u) / nf;
    hud_st.sort_t10  = (d.cpu_sort_ms * 10u) / nf;
    hud_st.ioaud_t10 = ((d.cpu_io_ms + d.cpu_audio_ms) * 10u) / nf;
    hud_st.fmv_t10   = (d.cpu_fmv_ms * 10u) / nf;
    if (hud_st.fmv_t10 > 0) {
        hud_st.ioaud_t10 += hud_st.fmv_t10;
    }
    hud_st.cpu_total_t10 = hud_st.step_t10 + hud_st.draw_t10 + hud_st.zlive_t10 +
                           hud_st.sort_t10 + hud_st.ioaud_t10;

    hud_st.opq3d_t10 = (d.gpu_opq3d_ms * 10u) / nf;
    hud_st.opq2d_t10 = (d.gpu_opq2d_ms * 10u) / nf;
    hud_st.trn_t10   = (d.gpu_trn_ms * 10u) / nf;
    hud_st.tex_t10   = (d.gpu_tex_ms * 10u) / nf;
    hud_st.swap_t10  = (d.gpu_swap_ms * 10u) / nf;
    hud_st.gpu_sub_t10 = hud_st.opq3d_t10 + hud_st.opq2d_t10 + hud_st.trn_t10 + hud_st.tex_t10;

    /* work_t10 real medido pelo laco do applet (ou soma quando maior) */
    {
        unsigned game_gl_ms = d.cpu_game_ms + d.cpu_sort_ms + d.gpu_trn_ms;
        unsigned measured_t10 = (game_gl_ms * 10u) / nf;

        hud_st.work_t10 = measured_t10 > (hud_st.cpu_total_t10 + hud_st.gpu_sub_t10)
                              ? measured_t10
                              : (hud_st.cpu_total_t10 + hud_st.gpu_sub_t10);
    }
    hud_st.peak_ms = zp_peak_work_hud;
    hud_st.vs2 = zp_vs2_hud;
    hud_st.vs3 = zp_vs3_hud;
    hud_st.vs4 = zp_vs4_hud;

    hud_st.d3d_pf  = (zp_acc.draws_3d - hud_prev_snap.draws_3d) / nf;
    hud_st.d2d_pf  = (zp_acc.draws_2d - hud_prev_snap.draws_2d) / nf;
    hud_st.dtrn_pf = (zp_acc.draws_trn - hud_prev_snap.draws_trn) / nf;
    hud_st.v3d_pf  = (zp_acc.verts_3d - hud_prev_snap.verts_3d) / nf;
    hud_st.v2d_pf  = (zp_acc.verts_2d - hud_prev_snap.verts_2d) / nf;
    hud_st.vtrn_pf = (zp_acc.verts_trn - hud_prev_snap.verts_trn) / nf;
    hud_st.tstrips_pf = (zp_acc.tstrips_cnt - hud_prev_snap.tstrips_cnt) / nf;

    zstrip_peek_tex_window(&binds, &uniq);
    hud_st.binds_pf = binds / nf;
    hud_st.uniq_tex = uniq;
    hud_st.live_tex = zstrip_tex_live_count();
    hud_st.morph_pf = (morph_now - hud_prev_morph) / nf;
    hud_st.land_pf  = (&zdraw_land_n != 0 && zdraw_land_n > 0) ? (zdraw_land_sum / zdraw_land_n) : 0u;

    /* Seleciona Top 6 tasks raiz por incl_ms */
    hud_st.top_n = 0;
    for (i = 0; i < 6; i++) {
        unsigned best = 0;
        int bi = -1;
        char dummy[32];

        for (k = 0; k < ZP_TASK_CAP; k++) {
            if (zp_tasks[k].key != 0 && zp_tasks[k].hud_incl_ms > best) {
                best = zp_tasks[k].hud_incl_ms;
                bi = k;
            }
        }
        if (bi < 0 || best == 0) {
            break;
        }
        hud_st.top[i].fn = zp_tasks[bi].fn;
        hud_st.top[i].is_draw = zp_tasks[bi].is_draw;
        hud_st.top[i].incl_t10 = (zp_tasks[bi].hud_incl_ms * 10u) / nf;
        hud_st.top[i].self_t10 = (zp_tasks[bi].hud_self_ms * 10u) / nf;
        hud_st.top[i].calls_pf = (zp_tasks[bi].hud_calls + nf / 2u) / nf;
        resolve_task_name(zp_tasks[bi].fn, hud_st.top[i].label,
                          (int)sizeof hud_st.top[i].label, dummy, (int)sizeof dummy);
        zp_tasks[bi].hud_incl_ms = 0;
        zp_tasks[bi].hud_self_ms = 0;
        zp_tasks[bi].hud_calls = 0;
        hud_st.top_n++;
    }
    for (k = 0; k < ZP_TASK_CAP; k++) {
        zp_tasks[k].hud_incl_ms = 0;
        zp_tasks[k].hud_self_ms = 0;
        zp_tasks[k].hud_calls = 0;
    }

    hud_prev_snap = zp_acc;
    hud_prev_morph = morph_now;
    hud_since_ms = now_ms;
    hud_frames = 0;
    zp_vs2_hud = zp_vs3_hud = zp_vs4_hud = 0;
    zp_peak_work_hud = 0;
    hud_st.valid = 1;
}

static void zmenu_write_gfx_cfg(const struct zgfx_cfg *c, int clean_legacy);

void zhud_init(void)
{
    char buf[8];
    int i, n;
    int boot_prof = zstrip_gfx_boot_prof();

    zprof_file_log = 0;
    if (boot_prof == 3) {
        zprof_mode = 1;
        zprof_file_log = 1;
    } else if (boot_prof >= 0 && boot_prof <= 2) {
        zprof_mode = boot_prof;
    }
    n = zfile_read("udata/prof.cfg", buf, 7);
    if (n <= 0) {
        n = zfile_read("prof.cfg", buf, 7);
    }
    if (n > 0) {
        for (i = 0; i < n; i++) {
            if (buf[i] == '1') {
                zprof_mode = 1;
            } else if (buf[i] == '2') {
                zprof_mode = 2;
            } else if (buf[i] == '0') {
                zprof_mode = 0;
            } else if (buf[i] == 'L' || buf[i] == 'l') {
                zprof_file_log = 1;
            }
        }
    }
    if (!zstrip_gfx_cfg_was_valid()) {
        struct zgfx_cfg boot_cfg;

        zstrip_gfx_get(&boot_cfg);
        zmenu_write_gfx_cfg(&boot_cfg, 0);
        zlogd("tgfx", "udata/gfx.cfg padrao DC gerado no boot", boot_cfg.drawdist);
    }
    if (zprof_mode != 0) {
        if (zprof_file_log) {
            static const char hdr[] = "# sa1z tprof log\n";

            (void)zfile_mkdir("udata");
            (void)zfile_write("udata/tprof.log", hdr, (int)sizeof hdr - 1);
        }
        zlogd("tprof", "profiler HUD ativo no boot (modo)", zprof_mode);
    }
}

void zhud_toggle(void)
{
    zprof_mode = (zprof_mode + 1) % 3;
    hud_since_ms = 0;
    hud_frames = 0;
    hud_st.valid = 0;
    zlogd("tprof", "profiler HUD alternado (modo)", zprof_mode);
}

int zhud_get_prof_cfg(void)
{
    if (zprof_mode == 1 && zprof_file_log) {
        return 3;
    }
    return zprof_mode;
}

void zhud_set_prof_cfg(int mode)
{
    int prev_mode = zprof_mode;
    int prev_log = zprof_file_log;

    if (mode == 3) {
        zprof_mode = 1;
        zprof_file_log = 1;
    } else if (mode == 1 || mode == 2) {
        zprof_mode = mode;
        zprof_file_log = 0;
    } else {
        zprof_mode = 0;
        zprof_file_log = 0;
    }
    if (zprof_file_log && !prev_log) {
        static const char hdr[] = "# sa1z tprof log\n";

        (void)zfile_mkdir("udata");
        (void)zfile_write("udata/tprof.log", hdr, (int)sizeof hdr - 1);
    }
    if (zprof_mode != prev_mode) {
        hud_since_ms = 0;
        hud_frames = 0;
        hud_st.valid = 0;
    }
}

static void draw_timeline_64f(int x0, int y0, int w, int h)
{
    int i, bx = x0 + 4, by = y0 + h - 3, max_h = h - 13;

    fill_rect(x0, y0, w, h, 0xC8080E18u);
    fill_rect(x0, y0, w, 1, 0x8037474Fu);
    draw_str(x0 + 4, y0 + 2, "TIMELINE 64F (AZUL:CPU LRNJ:GL VERM:>33MS)", 0xFFB0BEC5u);

    /* Escala vertical: 0..50 ms -> max_h px (16.7ms = 33%, 33.3ms = 67%) */
    for (i = 0; i < HIST_N; i++) {
        unsigned idx = (zp_hist_wr + (unsigned)i) & (HIST_N - 1u);
        unsigned c_ms = zp_hist[idx].cpu_ms;
        unsigned g_ms = zp_hist[idx].gpu_ms;
        unsigned s_ms = zp_hist[idx].swap_ms;
        unsigned work = c_ms + g_ms;
        int ch = (int)((c_ms * (unsigned)max_h) / 50u);
        int gh = (int)((g_ms * (unsigned)max_h) / 50u);
        int sh = (int)((s_ms * (unsigned)max_h) / 50u);
        int xx = bx + i * 4;
        unsigned c_col = work > 34u ? 0xFFFF5252u : 0xFF29B6F6u;
        unsigned g_col = work > 34u ? 0xFFFF7043u : 0xFFFFA726u;

        if (ch > max_h) ch = max_h;
        if (ch + gh > max_h) gh = max_h - ch;
        if (ch + gh + sh > max_h) sh = max_h - ch - gh;
        if (sh > 0) {
            fill_rect(xx, by - ch - gh - sh, 3, sh, 0x88263238u);
        }
        if (gh > 0) {
            fill_rect(xx, by - ch - gh, 3, gh, g_col);
        }
        if (ch > 0) {
            fill_rect(xx, by - ch, 3, ch, c_col);
        }
    }
    /* Linhas tracejadas de referencia: 33.3 ms (30 fps) e 16.7 ms (60 fps) */
    {
        int y30 = by - (max_h * 2) / 3;
        int y60 = by - max_h / 3;

        for (i = 0; i < 64 * 4; i += 8) {
            fill_rect(bx + i, y30, 5, 1, 0xE0FFD740u);
            fill_rect(bx + i, y60, 4, 1, 0xB069F0AEu);
        }
        draw_str(bx + 258, y30 - 4, "33M", 0xFFFFD740u);
        draw_str(bx + 258, y60 - 4, "16M", 0xFF69F0AEu);
    }
}

static void draw_stacked_bar(int x, int y, int w, int h,
                             const unsigned *vals_t10, const unsigned *cols, int n,
                             unsigned scale_t10)
{
    int i, cur = x;

    fill_rect(x, y, w, h, 0xA0141E2Cu);
    for (i = 0; i < n; i++) {
        int seg = (int)((vals_t10[i] * (unsigned)w) / scale_t10);

        if (seg <= 0 && vals_t10[i] >= 2u) {
            seg = 1;
        }
        if (cur + seg > x + w) {
            seg = x + w - cur;
        }
        if (seg > 0) {
            fill_rect(cur, y, seg, h, cols[i]);
            cur += seg;
        }
    }
    /* Marcador de 16.7 ms (meio do orcamento de 33.3 ms) */
    fill_rect(x + w / 2, y, 1, h, 0xC0FFFFFFu);
}

void zhud_draw(unsigned now_ms, unsigned free_kb, unsigned min_free_kb, unsigned total_kb)
{
    int cur_mode = &game_mode != 0 ? game_mode : -1;
    int cur_stg  = &stage_current != 0 ? (int)stage_current : -1;
    int cur_act  = &act_current != 0 ? (int)act_current : -1;
    int cur_chr  = &character_current != 0 ? (int)character_current : -1;
    int cur_ev   = (&demo_playing != 0 && demo_playing && &demo_event != 0) ? demo_event : -1;
    unsigned tex;
    char line[120], *p, *e = line + sizeof line - 1;

    if (zprof_mode == 0) {
        return;
    }

    hud_frames++;
    log_frames++;
    if (hud_since_ms == 0) {
        hud_since_ms = now_ms;
        log_since_ms = now_ms;
        hud_prev_snap = zp_acc;
        log_prev_snap = zp_acc;
        hud_prev_morph = zlive_morph_rebuilds != 0 ? zlive_morph_rebuilds() : 0u;
        log_prev_morph = hud_prev_morph;
        log_last_mode = cur_mode;
        log_last_stage = cur_stg;
        log_last_act = cur_act;
        log_last_ev = cur_ev;
    }

    /* Troca de cena/modo/overlay descarrega imediatamente a janela anterior no log */
    if (zp_ovl_dirty || cur_mode != log_last_mode || cur_stg != log_last_stage ||
        cur_act != log_last_act || cur_ev != log_last_ev) {
        if (log_frames > 4u) {
            flush_tprof_log(now_ms, "scene", free_kb);
        } else {
            log_since_ms = now_ms;
            log_prev_snap = zp_acc;
            log_frames = 0;
            zp_ovl_dirty = 0;
        }
        log_last_mode = cur_mode;
        log_last_stage = cur_stg;
        log_last_act = cur_act;
        log_last_ev = cur_ev;
    } else if (now_ms - log_since_ms >= 4000u) {
        flush_tprof_log(now_ms, "4s", free_kb);
    }

    if (now_ms - hud_since_ms >= 1000u) {
        update_hud_window(now_ms);
    }
    if (!hud_st.valid) {
        return;
    }

    tex = ensure_atlas();
    if (tex == 0) {
        return;
    }
    hud_nv = 0;

    /* 1. Faixa superior (comum aos modos 1 e 2) */
    fill_rect(6, 4, 628, 13, 0xD808101Cu);
    fill_rect(6, 17, 628, 1, 0xA029B6F6u);
    {
        unsigned fps_col = hud_st.fps_t10 >= 285u ? 0xFF69F0AEu
                         : hud_st.fps_t10 >= 195u ? 0xFFFFD740u : 0xFFFF5252u;

        p = ps(line, e, "FPS ");
        p = ptenths(p, e, hud_st.fps_t10, 2);
        *p = 0;
        draw_str(10, 6, line, fps_col);

        p = ps(line, e, "WORK ");
        p = ptenths(p, e, hud_st.work_t10, 2);
        p = ps(p, e, "/33.3M PK:");
        p = pu_pad(p, e, hud_st.peak_ms, 2);
        p = ps(p, e, "  VS ");
        p = pu(p, e, hud_st.vs2); p = ps(p, e, "/");
        p = pu(p, e, hud_st.vs3); p = ps(p, e, "/");
        p = pu(p, e, hud_st.vs4);
        p = ps(p, e, "  ");
        p = ps(p, e, mode_short(cur_mode));
        p = ps(p, e, " ");
        if (cur_stg >= 0) {
            p = pu_pad(p, e, (unsigned)cur_stg, 2);
            p = ps(p, e, "-");
            p = pu(p, e, (unsigned)(cur_act < 0 ? 0 : cur_act));
        } else {
            p = ps(p, e, "--");
        }
        p = ps(p, e, " ");
        p = ps(p, e, char_short(cur_chr));
        p = ps(p, e, " [");
        p = ps(p, e, zp_last_ovl);
        p = ps(p, e, "]  RAM ");
        p = ptenths(p, e, (free_kb * 10u) / 1024u, 2);
        p = ps(p, e, "M(MIN ");
        p = ptenths(p, e, (min_free_kb * 10u) / 1024u, 2);
        p = ps(p, e, "M)");
        *p = 0;
        draw_str(66, 6, line, 0xFFECEFF1u);
    }

    /* Modo 2: compacto (faixa + 2 barras empilhadas + timeline 64F) */
    if (zprof_mode == 2) {
        unsigned cvals[5], gvals[4];
        static const unsigned ccols[5] = {
            0xFF29B6F6u, 0xFF26C6DAu, 0xFF66BB6Au, 0xFFAB47BCu, 0xFFFFCA28u
        };
        static const unsigned gcols[4] = {
            0xFFFFA726u, 0xFFEC407Au, 0xFFFFEE58u, 0xFFE040FBu
        };

        fill_rect(6, 20, 314, 34, 0xC408101Cu);
        cvals[0] = hud_st.step_t10; cvals[1] = hud_st.draw_t10;
        cvals[2] = hud_st.zlive_t10; cvals[3] = hud_st.sort_t10; cvals[4] = hud_st.ioaud_t10;
        gvals[0] = hud_st.opq3d_t10; gvals[1] = hud_st.trn_t10;
        gvals[2] = hud_st.opq2d_t10; gvals[3] = hud_st.tex_t10;

        p = ps(line, e, "CPU "); p = ptenths(p, e, hud_st.cpu_total_t10, 2); p = ps(p, e, "M"); *p = 0;
        draw_str(10, 23, line, 0xFF29B6F6u);
        draw_stacked_bar(78, 24, 236, 6, cvals, ccols, 5, 333u);

        p = ps(line, e, "GPU "); p = ptenths(p, e, hud_st.gpu_sub_t10, 2); p = ps(p, e, "M"); *p = 0;
        draw_str(10, 34, line, 0xFFFFA726u);
        draw_stacked_bar(78, 35, 236, 6, gvals, gcols, 4, 333u);

        draw_timeline_64f(324, 20, 310, 44);
        zstrip_hud_submit(tex, hud_xy, hud_uv, hud_rgba, hud_nv);
        return;
    }

    /* Modo 1: Overlay Completo de Perfil CPU + GPU + Tasks + Cargas */
    /* Painel Esquerdo: CPU + Top 6 Tasks Raiz */
    fill_rect(6, 20, 314, 202, 0xDC060C16u);
    fill_rect(6, 20, 314, 1, 0xB029B6F6u);
    {
        unsigned cvals[5];
        static const unsigned ccols[5] = {
            0xFF4FC3F7u, 0xFF4DD0E1u, 0xFF81C784u, 0xFFCE93D8u, 0xFFFFD54Fu
        };
        static const char *const cnames[5] = {
            "STEP LOGIC", "TASK DRAW ", "ZLIVE 3D  ", "TRN SORT  ", "IO+AUD+FMV"
        };
        int i, ry = 44;

        cvals[0] = hud_st.step_t10;
        cvals[1] = hud_st.draw_t10;
        cvals[2] = hud_st.zlive_t10;
        cvals[3] = hud_st.sort_t10;
        cvals[4] = hud_st.ioaud_t10;

        p = ps(line, e, "CPU TOTAL ");
        p = ptenths(p, e, hud_st.cpu_total_t10, 2);
        p = ps(p, e, "MS / 33.3MS (");
        p = pu_pad(p, e, (hud_st.cpu_total_t10 * 100u) / 333u, 3);
        p = ps(p, e, "%)");
        *p = 0;
        draw_str(10, 23, line, 0xFFB3E5FCu);
        draw_stacked_bar(10, 33, 304, 8, cvals, ccols, 5, 333u);

        for (i = 0; i < 5; i++, ry += 11) {
            unsigned pct = hud_st.work_t10 ? (cvals[i] * 100u) / hud_st.work_t10 : 0u;

            p = ps(line, e, cnames[i]);
            p = ps(p, e, " ");
            p = ptenths(p, e, cvals[i], 2);
            p = ps(p, e, "MS ");
            p = pu_pad(p, e, pct, 2);
            p = ps(p, e, "%");
            *p = 0;
            draw_str(10, ry, line, ccols[i]);
            draw_hbar(150, ry + 1, 164, 6, cvals[i], 200u, ccols[i]);
        }

        fill_rect(10, 102, 304, 1, 0x80455A64u);
        draw_str(10, 105, "TOP ROOT TASKS (INCL/SELF MS  BAR=SELF+3D)", 0xFFCFD8DCu);
        ry = 116;
        for (i = 0; i < 6; i++, ry += 17) {
            if (i >= hud_st.top_n) {
                draw_str(10, ry, "- SEM ATIVIDADE ACIMA DE 0.1MS -", 0xFF78909Cu);
                break;
            }
            p = pu(line, e, (unsigned)(i + 1));
            p = ps(p, e, hud_st.top[i].is_draw ? " D " : " S ");
            p = ps(p, e, hud_st.top[i].label);
            *p = 0;
            draw_str(10, ry, line, hud_st.top[i].is_draw ? 0xFF80DEEAu : 0xFFFFF59Du);

            p = ptenths(line, e, hud_st.top[i].incl_t10, 2);
            p = ps(p, e, "/");
            p = ptenths(p, e, hud_st.top[i].self_t10, 2);
            p = ps(p, e, "MS X");
            p = pu(p, e, hud_st.top[i].calls_pf);
            *p = 0;
            draw_str(142, ry, line, 0xFFECEFF1u);

            /* Barra dupla 5px: cor cheia = self CPU; ciano translucido = 3D/GL filho */
            fill_rect(10, ry + 9, 304, 5, 0xA0141E2Cu);
            {
                unsigned incl = hud_st.top[i].incl_t10 > 200u ? 200u : hud_st.top[i].incl_t10;
                unsigned self = hud_st.top[i].self_t10 > incl ? incl : hud_st.top[i].self_t10;
                int w_incl = (int)((incl * 304u) / 200u);
                int w_self = (int)((self * 304u) / 200u);

                if (w_incl > 0) {
                    fill_rect(10, ry + 9, w_incl, 5, 0x9826C6DAu);
                }
                if (w_self > 0) {
                    fill_rect(10, ry + 9, w_self, 5,
                              hud_st.top[i].is_draw ? 0xFF84FFFFu : 0xFFFFD740u);
                }
            }
        }
    }

    /* Painel Direito Superior: Histograma de 64 Quadros */
    draw_timeline_64f(324, 20, 310, 52);

    /* Painel Direito Inferior: GPU / GLES1 + Barras de Carga/Pools */
    fill_rect(324, 75, 310, 147, 0xDC060C16u);
    fill_rect(324, 75, 310, 1, 0xB0FFA726u);
    {
        unsigned gvals[4];
        static const unsigned gcols[4] = {
            0xFFFFB74Du, 0xFFF48FB1u, 0xFFFFF176u, 0xFFEA80FCu
        };
        static const char *const gnames[5] = {
            "GL OPQ 3D ", "GL TRN 3D2", "GL OPQ 2D ", "GL TEX UP ", "VSYNC SWAP"
        };
        unsigned g5[5];
        static const unsigned gc5[5] = {
            0xFFFFB74Du, 0xFFF48FB1u, 0xFFFFF176u, 0xFFEA80FCu, 0xFFB0BEC5u
        };
        int i, ry = 99;

        gvals[0] = hud_st.opq3d_t10;
        gvals[1] = hud_st.trn_t10;
        gvals[2] = hud_st.opq2d_t10;
        gvals[3] = hud_st.tex_t10;
        g5[0] = gvals[0]; g5[1] = gvals[1]; g5[2] = gvals[2]; g5[3] = gvals[3];
        g5[4] = hud_st.swap_t10;

        p = ps(line, e, "GPU GL ");
        p = ptenths(p, e, hud_st.gpu_sub_t10, 2);
        p = ps(p, e, "MS | SWAP ");
        p = ptenths(p, e, hud_st.swap_t10, 2);
        p = ps(p, e, "MS");
        *p = 0;
        draw_str(328, 78, line, 0xFFFFE082u);
        draw_stacked_bar(328, 88, 300, 8, gvals, gcols, 4, 333u);

        for (i = 0; i < 5; i++, ry += 11) {
            p = ps(line, e, gnames[i]);
            p = ps(p, e, " ");
            p = ptenths(p, e, g5[i], 2);
            p = ps(p, e, "MS");
            *p = 0;
            draw_str(328, ry, line, gc5[i]);
            draw_hbar(444, ry + 1, 184, 6, g5[i], i == 4 ? 333u : 200u, gc5[i]);
        }

        fill_rect(328, 156, 300, 1, 0x80455A64u);
        ry = 160;

        /* 1. Draw calls/quadro (<=23 chars -> x fim <= 466; barra em x=496..628) */
        {
            unsigned tot_d = hud_st.d3d_pf + hud_st.d2d_pf + hud_st.dtrn_pf;

            p = ps(line, e, "DRW ");
            p = pu_pad(p, e, tot_d, 3);
            p = ps(p, e, " 3D:");
            p = pu_pad(p, e, hud_st.d3d_pf, 3);
            p = ps(p, e, " T:");
            p = pu_pad(p, e, hud_st.dtrn_pf, 3);
            *p = 0;
            draw_str(328, ry, line, 0xFFFFE082u);
            draw_hbar(496, ry + 1, 132, 6, tot_d, 400u, 0xFFFFB74Du);
            ry += 12;
        }
        /* 2. Vertices 3D/quadro */
        p = ps(line, e, "V3D ");
        p = pu_pad(p, e, hud_st.v3d_pf, 5);
        p = ps(p, e, " 2D:");
        p = pu_pad(p, e, hud_st.v2d_pf, 4);
        *p = 0;
        draw_str(328, ry, line, 0xFFC8E6C9u);
        draw_hbar(496, ry + 1, 132, 6, hud_st.v3d_pf, 24000u, 0xFF81C784u);
        ry += 12;

        /* 3. Pool translucido (TLIST_VERTS = 8192) */
        p = ps(line, e, "TRN ");
        p = pu_pad(p, e, hud_st.vtrn_pf, 4);
        p = ps(p, e, "/8K STR:");
        p = pu_pad(p, e, hud_st.tstrips_pf, 3);
        *p = 0;
        draw_str(328, ry, line, 0xFFF8BBD0u);
        draw_hbar(496, ry + 1, 132, 6, hud_st.vtrn_pf, 8192u, 0xFFF48FB1u);
        ry += 12;

        /* 4. Texturas + Morph + Terreno */
        p = ps(line, e, "TX:");
        p = pu_pad(p, e, hud_st.live_tex, 3);
        p = ps(p, e, " B:");
        p = pu_pad(p, e, hud_st.binds_pf, 3);
        p = ps(p, e, " MC:");
        p = pu_pad(p, e, hud_st.morph_pf, 2);
        *p = 0;
        draw_str(328, ry, line, 0xFFE1BEE7u);
        draw_hbar(496, ry + 1, 132, 6, hud_st.live_tex, 1024u, 0xFFCE93D8u);
        ry += 12;

        /* 5. Orcamento de RAM + Resolucao (3D>2D) + DD% */
        {
            unsigned tot_m = (total_kb >= free_kb && total_kb > 0)
                                 ? total_kb
                                 : (free_kb > 32768u ? 65536u : 32768u);
            unsigned used_kb = tot_m > free_kb ? (tot_m - free_kb) : 0u;
            int dd = &zdraw_pct != 0 ? zdraw_pct : 100;
            int vpw = 640, vph = 480, w3d = 640, h3d = 480, is_auto = 0;

            zstrip_viewport_size(&vpw, &vph);
            zstrip_render3d_size(&w3d, &h3d, &is_auto);
            p = line;
            if (is_auto) {
                p = ps(p, e, "A");
            }
            if (w3d != vpw || h3d != vph) {
                p = pu(p, e, (unsigned)h3d);
                p = ps(p, e, "P>");
                p = pu(p, e, (unsigned)vph);
                p = ps(p, e, "P");
            } else {
                p = pu(p, e, (unsigned)vpw);
                p = ps(p, e, "X");
                p = pu(p, e, (unsigned)vph);
            }
            p = ps(p, e, " L:");
            p = pu_pad(p, e, hud_st.land_pf, 3);
            p = ps(p, e, " D:");
            p = pu(p, e, (unsigned)dd);
            p = ps(p, e, "%");
            *p = 0;
            draw_str(328, ry, line, free_kb < 6144u ? 0xFFFF5252u : 0xFFB2DFDBu);
            draw_hbar(496, ry + 1, 132, 6, used_kb, tot_m,
                      free_kb < 6144u ? 0xFFFF5252u : 0xFF4DB6ACu);
        }
    }

    zstrip_hud_submit(tex, hud_xy, hud_uv, hud_rgba, hud_nv);
}

/* ============================================================================
 * Menu in-game de Configuracao do Port Zeebo (L + R + Baixo por 3 s ou '*')
 * Edita todos os parametros ao vivo sem resetar o jogo e persiste em udata/
 * ============================================================================ */

#define ZM_DGT_TB (1u << 1)
#define ZM_DGT_TA (1u << 2)
#define ZM_DGT_ST (1u << 3)
#define ZM_DGT_KU (1u << 4)
#define ZM_DGT_KD (1u << 5)
#define ZM_DGT_KL (1u << 6)
#define ZM_DGT_KR (1u << 7)
#define ZM_DGT_TX (1u << 10)
#define ZM_DGT_TR (1u << 16)
#define ZM_DGT_TL (1u << 17)

enum {
    ZM_ROW_PRESET = 0,
    ZM_ROW_RES3D,
    ZM_ROW_UPSCALE,
    ZM_ROW_DYNRES,
    ZM_ROW_DRAWDIST,
    ZM_ROW_FILTER,
    ZM_ROW_BPP,
    ZM_ROW_FASTALPHA,
    ZM_ROW_DITHER,
    ZM_ROW_WOBBLE,
    ZM_ROW_WELD,
    ZM_ROW_ANIM,
    ZM_ROW_LANTERN,
    ZM_ROW_WIDE,
    ZM_ROW_FPS,
    ZM_ROW_DLC,
    ZM_ROW_SUPER,
    ZM_ROW_LANG,
    ZM_ROW_VOICE,
    ZM_ROW_TEX,
    ZM_ROW_VMU,
    ZM_ROW_FREECAM,
    ZM_ROW_PROF,
    ZM_ROW_SUBMENU,
    ZM_ROW_SAVE,
    ZM_ROWS
};

enum {
    ZF_ROW_PRESET = 0,
    ZF_ROW_FOOTPRINTS,
    ZF_ROW_PARTNER_AI,
    ZF_ROW_FLORA_FAUNA,
    ZF_ROW_WEATHER,
    ZF_ROW_CROWDS,
    ZF_ROW_MIRRORS_WATER,
    ZF_ROW_SHADOWS,
    ZF_ROW_FX_GLARE,
    ZF_ROW_DEBUG_SPAWN,
    ZF_ROW_BACK,
    ZF_ROW_SAVE,
    ZF_ROWS
};

static int menu_open;
static int menu_page; /* 0 = Graficos & QoL, 1 = Efeitos de Fase & CPU (T26) */
static int menu_row;
static int menu_preset;      /* 0=custom, 1=padrao DC, 2=PS1+HUD480p, 3=turbo 240p, 4=qualidade 16bpp */
static int menu_feat_preset; /* 0=custom, 1=tudo DC, 2=recomendado Zeebo, 3=max FPS */
static int menu_wait_rel;
static int menu_rep_dir;
static unsigned menu_rep_ticks;
static unsigned menu_toast_until;
static int menu_toast_kind; /* 1 = salvo, 2 = cancelado */
static struct zgfx_cfg menu_cfg;
static struct zgfx_cfg menu_backup;

static const int opt_res3d[] = {100, 75, 62, 50, 37, 25, -1};
static const int opt_dynres[] = {100, 75, 50};
static const int opt_dd[] = {10, 25, 35, 50, 65, 75, 100};
static const int opt_bpp[] = {32, 16, 8, 4};

static int find_opt_idx(const int *arr, int n, int val, int def_idx)
{
    int i;

    for (i = 0; i < n; i++) {
        if (arr[i] == val) {
            return i;
        }
    }
    return def_idx;
}

static int detect_preset(const struct zgfx_cfg *c)
{
    if (c->res3d == 100 && c->dynres == 100 && c->drawdist == 100 &&
        c->filter == 0 && c->bpp == 32 && c->fastalpha == 0 &&
        c->dither == 1 && c->wobble == 0 && c->weld == 1 && c->anim == 0) {
        return 1; /* PADRAO DC */
    }
    if (c->res3d == 50 && c->upscale == 1 && c->dynres == 50 &&
        c->drawdist == 50 && c->filter == 1 && c->bpp == 8 &&
        c->fastalpha == 1 && c->dither == 0 && c->wobble == 1 &&
        c->weld == 0 && c->anim == 1) {
        return 2; /* MODO PS1 + HUD 480P */
    }
    if (c->res3d == 100 && c->dynres == 50 && c->drawdist == 25 &&
        c->filter == 1 && c->bpp == 4 && c->fastalpha == 1 &&
        c->dither == 0 && c->wobble == 0 && c->weld == 0 && c->anim == 2) {
        return 3; /* TURBO 240P MAX FPS */
    }
    if (c->res3d == 75 && c->upscale == 0 && c->dynres == 100 &&
        c->drawdist == 50 && c->filter == 0 && c->bpp == 16 &&
        c->fastalpha == 0 && c->dither == 1 && c->wobble == 0 &&
        c->weld == 1 && c->anim == 1) {
        return 4; /* EQUILIBRADO 360P>480P 16BPP */
    }
    return 0;
}

static void apply_preset_idx(int p, struct zgfx_cfg *c)
{
    if (p == 1) { /* PADRAO DC */
        c->res3d = 100;
        c->upscale = 0;
        c->dynres = 100;
        c->drawdist = 100;
        c->filter = 0;
        c->bpp = 32;
        c->fastalpha = 0;
        c->dither = 1;
        c->wobble = 0;
        c->weld = 1;
        c->anim = 0;
    } else if (p == 2) { /* MODO PS1 + HUD 480P */
        c->res3d = 50;
        c->upscale = 1;
        c->dynres = 50;
        c->drawdist = 50;
        c->filter = 1;
        c->bpp = 8;
        c->fastalpha = 1;
        c->dither = 0;
        c->wobble = 1;
        c->weld = 0;
        c->anim = 1;
    } else if (p == 3) { /* TURBO 240P MAX FPS */
        c->res3d = 100;
        c->upscale = 1;
        c->dynres = 50;
        c->drawdist = 25;
        c->filter = 1;
        c->bpp = 4;
        c->fastalpha = 1;
        c->dither = 0;
        c->wobble = 0;
        c->weld = 0;
        c->anim = 2;
    } else if (p == 4) { /* EQUILIBRADO 360P>480P 16BPP */
        c->res3d = 75;
        c->upscale = 0;
        c->dynres = 100;
        c->drawdist = 50;
        c->filter = 0;
        c->bpp = 16;
        c->fastalpha = 0;
        c->dither = 1;
        c->wobble = 0;
        c->weld = 1;
        c->anim = 1;
    }
}

static int detect_feat_preset(const struct zgfx_cfg *c)
{
    int i, all0 = 1, all1 = 1, all2 = 1;

    for (i = 0; i < 8; i++) {
        if (c->feat[i] != 0) all0 = 0;
        if (c->feat[i] != 1) all1 = 0;
        if (c->feat[i] != 2) all2 = 0;
    }
    if (all0) return 1; /* TUDO PADRAO DC */
    if (all1) return 2; /* RECOMENDADO ZEEBO */
    if (all2) return 3; /* MAXIMO FPS */
    return 0;
}

static void apply_feat_preset_idx(int p, struct zgfx_cfg *c)
{
    int i, v;

    if (p == 1) v = 0;
    else if (p == 2) v = 1;
    else if (p == 3) v = 2;
    else return;
    for (i = 0; i < 8; i++) {
        c->feat[i] = v;
    }
}

static void zmenu_write_gfx_cfg(const struct zgfx_cfg *c, int clean_legacy)
{
    char buf[768];
    char *p, *e = buf + sizeof(buf) - 1;

    (void)zfile_mkdir("udata");

    /* udata/gfx.cfg unificado (~240 B, todas as 30 chaves do port) */
    p = ps(buf, e, "res3d=");
    if (c->res3d < 0) {
        p = ps(p, e, "auto\n");
    } else {
        p = pu(p, e, (unsigned)c->res3d);
        p = ps(p, e, "\n");
    }
    p = ps(p, e, "upscale=");
    p = ps(p, e, c->upscale ? "nearest\n" : "linear\n");
    p = ps(p, e, "dynres=");
    p = pu(p, e, (unsigned)c->dynres);
    p = ps(p, e, "\ndrawdist=");
    p = pu(p, e, (unsigned)c->drawdist);
    p = ps(p, e, "\nbpp=");
    p = pu(p, e, (unsigned)c->bpp);
    p = ps(p, e, "\nfilter=");
    p = ps(p, e, c->filter ? "nearest\n" : "linear\n");
    p = ps(p, e, "fastalpha=");
    p = pu(p, e, (unsigned)(c->fastalpha ? 1 : 0));
    p = ps(p, e, "\ndither=");
    p = pu(p, e, (unsigned)(c->dither ? 1 : 0));
    p = ps(p, e, "\nwobble=");
    p = pu(p, e, (unsigned)c->wobble);
    p = ps(p, e, "\nweld=");
    p = pu(p, e, (unsigned)(c->weld ? 1 : 0));
    p = ps(p, e, "\nanim=");
    p = pu(p, e, (unsigned)c->anim);
    p = ps(p, e, "\nlantern=");
    p = pu(p, e, (unsigned)(c->lantern ? 1 : 0));
    p = ps(p, e, "\nwide=");
    p = pu(p, e, (unsigned)(c->wide ? 1 : 0));
    p = ps(p, e, "\nfps=");
    p = pu(p, e, c->fps60 ? 60u : 30u);
    p = ps(p, e, "\ndlc=");
    p = pu(p, e, (unsigned)c->dlc);
    p = ps(p, e, "\nsupersonic=");
    p = pu(p, e, (unsigned)c->supersonic);
    p = ps(p, e, "\nlang=");
    if (c->lang == 0) p = ps(p, e, "jp\n");
    else if (c->lang == 2) p = ps(p, e, "en\n");
    else if (c->lang == 3) p = ps(p, e, "es\n");
    else p = ps(p, e, "pt\n");
    p = ps(p, e, "voice=");
    p = ps(p, e, c->voice ? "en\n" : "jp\n");
    p = ps(p, e, "textures=");
    p = ps(p, e, c->tex == 3 ? "pt\n" : (c->tex == 2 ? "en\n" : (c->tex == 1 ? "jp\n" : "auto\n")));
    p = ps(p, e, "vmu=");
    p = pu(p, e, (unsigned)c->vmu);
    p = ps(p, e, "\nfreecam=");
    p = pu(p, e, (unsigned)c->freecam);
    p = ps(p, e, "\nfootprints=");
    p = pu(p, e, (unsigned)c->feat[0]);
    p = ps(p, e, "\npartner_ai=");
    p = pu(p, e, (unsigned)c->feat[1]);
    p = ps(p, e, "\nflora_fauna=");
    p = pu(p, e, (unsigned)c->feat[2]);
    p = ps(p, e, "\nweather=");
    p = pu(p, e, (unsigned)c->feat[3]);
    p = ps(p, e, "\ncrowds=");
    p = pu(p, e, (unsigned)c->feat[4]);
    p = ps(p, e, "\nmirrors_water=");
    p = pu(p, e, (unsigned)c->feat[5]);
    p = ps(p, e, "\nshadows=");
    p = pu(p, e, (unsigned)c->feat[6]);
    p = ps(p, e, "\nfx_glare=");
    p = pu(p, e, (unsigned)c->feat[7]);
    p = ps(p, e, "\ndebug_spawn=");
    p = pu(p, e, (unsigned)(c->debug_spawn ? 1 : 0));
    p = ps(p, e, "\nprof=");
    if (c->prof == 3) {
        p = ps(p, e, "1L\n");
    } else {
        p = pu(p, e, (unsigned)c->prof);
        p = ps(p, e, "\n");
    }
    (void)zfile_write("udata/gfx.cfg", buf, (int)(p - buf));

    if (clean_legacy) {
        /* Remove overrides legados separados para que udata/gfx.cfg seja fonte unica */
        (void)zfile_remove("udata/drawdist.cfg");
        (void)zfile_remove("udata/dynres.cfg");
        (void)zfile_remove("udata/prof.cfg");
    }
}

static void zmenu_save_files(const struct zgfx_cfg *c)
{
    zmenu_write_gfx_cfg(c, 1);
    zlogd("tgfx", "configuracoes salvas em udata/gfx.cfg", c->drawdist);
}

int zmenu_is_open(void)
{
    return menu_open;
}

int zmenu_wants_draw(void)
{
    return menu_open || menu_toast_until != 0;
}

void zmenu_toggle(void)
{
    if (!menu_open) {
        zstrip_gfx_get(&menu_cfg);
        menu_backup = menu_cfg;
        menu_preset = detect_preset(&menu_cfg);
        menu_feat_preset = detect_feat_preset(&menu_cfg);
        menu_page = 0;
        menu_row = 0;
        menu_wait_rel = 1;
        menu_rep_dir = 0;
        menu_rep_ticks = 0;
        menu_open = 1;
    } else {
        zmenu_save_files(&menu_cfg);
        menu_open = 0;
        menu_toast_kind = 1;
        menu_toast_until = zprof_clock_ms() + 2200u;
    }
}

static void zmenu_step_feat_row(int row, int delta)
{
    if (row == ZF_ROW_PRESET) {
        menu_feat_preset = (menu_feat_preset + delta + 4) % 4;
        if (menu_feat_preset > 0) {
            apply_feat_preset_idx(menu_feat_preset, &menu_cfg);
            zstrip_gfx_apply(&menu_cfg);
        }
        return;
    }
    if (row >= ZF_ROW_FOOTPRINTS && row <= ZF_ROW_FX_GLARE) {
        int id = row - ZF_ROW_FOOTPRINTS;
        menu_cfg.feat[id] = (menu_cfg.feat[id] + delta + 3) % 3;
        zstrip_gfx_apply(&menu_cfg);
        menu_feat_preset = detect_feat_preset(&menu_cfg);
        return;
    }
    if (row == ZF_ROW_DEBUG_SPAWN) {
        menu_cfg.debug_spawn ^= 1;
        zstrip_gfx_apply(&menu_cfg);
        return;
    }
    if (row == ZF_ROW_BACK) {
        menu_page = 0;
        menu_row = ZM_ROW_SUBMENU;
    }
}

static void zmenu_step_row(int row, int delta)
{
    int idx, n;

    if (menu_page == 1) {
        zmenu_step_feat_row(row, delta);
        return;
    }
    if (row == ZM_ROW_PRESET) {
        menu_preset = (menu_preset + delta + 5) % 5;
        if (menu_preset > 0) {
            apply_preset_idx(menu_preset, &menu_cfg);
            zstrip_gfx_apply(&menu_cfg);
        }
        return;
    }
    switch (row) {
    case ZM_ROW_RES3D:
        n = (int)(sizeof(opt_res3d) / sizeof(opt_res3d[0]));
        idx = find_opt_idx(opt_res3d, n, menu_cfg.res3d, 0);
        menu_cfg.res3d = opt_res3d[(idx + delta + n) % n];
        break;
    case ZM_ROW_UPSCALE:
        menu_cfg.upscale ^= 1;
        break;
    case ZM_ROW_DYNRES:
        n = (int)(sizeof(opt_dynres) / sizeof(opt_dynres[0]));
        idx = find_opt_idx(opt_dynres, n, menu_cfg.dynres, 0);
        menu_cfg.dynres = opt_dynres[(idx + delta + n) % n];
        break;
    case ZM_ROW_DRAWDIST:
        n = (int)(sizeof(opt_dd) / sizeof(opt_dd[0]));
        idx = find_opt_idx(opt_dd, n, menu_cfg.drawdist, 0);
        menu_cfg.drawdist = opt_dd[(idx + delta + n) % n];
        break;
    case ZM_ROW_FILTER:
        menu_cfg.filter ^= 1;
        break;
    case ZM_ROW_BPP:
        n = (int)(sizeof(opt_bpp) / sizeof(opt_bpp[0]));
        idx = find_opt_idx(opt_bpp, n, menu_cfg.bpp, 0);
        menu_cfg.bpp = opt_bpp[(idx + delta + n) % n];
        break;
    case ZM_ROW_FASTALPHA:
        menu_cfg.fastalpha ^= 1;
        break;
    case ZM_ROW_DITHER:
        menu_cfg.dither ^= 1;
        break;
    case ZM_ROW_WOBBLE:
        menu_cfg.wobble = (menu_cfg.wobble + delta + 3) % 3;
        break;
    case ZM_ROW_WELD:
        menu_cfg.weld ^= 1;
        break;
    case ZM_ROW_ANIM:
        menu_cfg.anim = (menu_cfg.anim + delta + 3) % 3;
        break;
    case ZM_ROW_LANTERN:
        menu_cfg.lantern ^= 1;
        break;
    case ZM_ROW_WIDE:
        menu_cfg.wide ^= 1;
        break;
    case ZM_ROW_FPS:
        menu_cfg.fps60 ^= 1;
        break;
    case ZM_ROW_DLC:
        menu_cfg.dlc = (menu_cfg.dlc + delta + 9) % 9;
        break;
    case ZM_ROW_SUPER:
        menu_cfg.supersonic = (menu_cfg.supersonic + delta + 3) % 3;
        break;
    case ZM_ROW_LANG:
        menu_cfg.lang = (menu_cfg.lang + delta + 4) % 4;
        break;
    case ZM_ROW_VOICE:
        menu_cfg.voice ^= 1;
        break;
    case ZM_ROW_TEX:
        menu_cfg.tex = (menu_cfg.tex + delta + 4) % 4;
        break;
    case ZM_ROW_VMU:
        menu_cfg.vmu = (menu_cfg.vmu + delta + 4) % 4;
        break;
    case ZM_ROW_FREECAM:
        menu_cfg.freecam = (menu_cfg.freecam + delta + 3) % 3;
        break;
    case ZM_ROW_PROF:
        menu_cfg.prof = (menu_cfg.prof + delta + 4) % 4;
        break;
    case ZM_ROW_SUBMENU:
        menu_page = 1;
        menu_row = 0;
        return;
    default:
        return;
    }
    zstrip_gfx_apply(&menu_cfg);
    menu_preset = detect_preset(&menu_cfg);
}

void zmenu_input(unsigned raw_press, unsigned raw_on, int lx, int ly)
{
    int vdir = 0, hdir = 0;
    int nrows = (menu_page == 1) ? ZF_ROWS : ZM_ROWS;
    int save_row = (menu_page == 1) ? ZF_ROW_SAVE : ZM_ROW_SAVE;

    if (!menu_open) {
        return;
    }
    if (menu_wait_rel) {
        if ((raw_on & (ZM_DGT_KU | ZM_DGT_KD | ZM_DGT_KL | ZM_DGT_KR |
                       ZM_DGT_TA | ZM_DGT_TB | ZM_DGT_ST | ZM_DGT_TX |
                       ZM_DGT_TL | ZM_DGT_TR)) == 0 &&
            lx > -48 && lx < 48 && ly > -48 && ly < 48) {
            menu_wait_rel = 0;
        }
        return;
    }

    /* Segurando L+R simultaneamente (ex.: fechando o zmenu com L+R+Baixo 3 s):
     * congela pagina e cursor para nao trocar aba nem rolar linhas durante o combo. */
    if ((raw_on & (ZM_DGT_TL | ZM_DGT_TR)) == (ZM_DGT_TL | ZM_DGT_TR)) {
        menu_rep_dir = 0;
        menu_rep_ticks = 0;
        return;
    }

    /* Gatilhos L ou R isolados alternam entre Pagina 1/2 e Pagina 2/2 */
    if (raw_press & (ZM_DGT_TL | ZM_DGT_TR)) {
        menu_page ^= 1;
        menu_row = (menu_page == 0) ? ZM_ROW_SUBMENU : 0;
        return;
    }

    if ((raw_press & ZM_DGT_KU) || ly < -64) vdir = -1;
    else if ((raw_press & ZM_DGT_KD) || ly > 64) vdir = 1;
    else if (raw_on & ZM_DGT_KU) vdir = -1;
    else if (raw_on & ZM_DGT_KD) vdir = 1;

    if (vdir != 0) {
        if ((raw_press & (ZM_DGT_KU | ZM_DGT_KD)) || menu_rep_dir != vdir) {
            menu_row = (menu_row + vdir + nrows) % nrows;
            menu_rep_dir = vdir;
            menu_rep_ticks = 0;
        } else if (++menu_rep_ticks >= 10u && (menu_rep_ticks % 4u) == 0u) {
            menu_row = (menu_row + vdir + nrows) % nrows;
        }
    } else {
        menu_rep_dir = 0;
        menu_rep_ticks = 0;
    }

    if (raw_press & ZM_DGT_KL) hdir = -1;
    else if (raw_press & ZM_DGT_KR) hdir = 1;
    else if (lx < -72 && menu_rep_ticks == 0) { hdir = -1; menu_rep_ticks = 1; }
    else if (lx > 72 && menu_rep_ticks == 0)  { hdir = 1;  menu_rep_ticks = 1; }

    if (hdir != 0 && menu_row < save_row) {
        zmenu_step_row(menu_row, hdir);
        return;
    }

    /* Botao X: na Pagina 2 volta para a Pagina 1; na Pagina 1 cancela e reverte */
    if (raw_press & ZM_DGT_TX) {
        if (menu_page == 1) {
            menu_page = 0;
            menu_row = ZM_ROW_SUBMENU;
            return;
        }
        menu_cfg = menu_backup;
        zstrip_gfx_apply(&menu_cfg);
        menu_open = 0;
        menu_toast_kind = 2;
        menu_toast_until = zprof_clock_ms() + 1800u;
        return;
    }

    /* Botao B ou Start em qualquer linha: salva em udata/ e fecha sem reset */
    if (raw_press & (ZM_DGT_TB | ZM_DGT_ST)) {
        zmenu_save_files(&menu_cfg);
        menu_open = 0;
        menu_toast_kind = 1;
        menu_toast_until = zprof_clock_ms() + 2200u;
        return;
    }

    /* Botao A: na linha SALVAR grava e fecha; nas demais avanca o valor (+1) */
    if (raw_press & ZM_DGT_TA) {
        if (menu_row == save_row) {
            zmenu_save_files(&menu_cfg);
            menu_open = 0;
            menu_toast_kind = 1;
            menu_toast_until = zprof_clock_ms() + 2200u;
        } else {
            zmenu_step_row(menu_row, 1);
        }
    }
}

static void format_row_value(int row, const struct zgfx_cfg *c, char *out, char *end)
{
    char *p = out;

    switch (row) {
    case ZM_ROW_PRESET:
        switch (menu_preset) {
        case 1: p = ps(p, end, "< PADRAO DC >"); break;
        case 2: p = ps(p, end, "< PS1 + HUD 480P >"); break;
        case 3: p = ps(p, end, "< TURBO 240P >"); break;
        case 4: p = ps(p, end, "< EQUILIBRADO 16B >"); break;
        default: p = ps(p, end, "< PERSONALIZADO >"); break;
        }
        break;
    case ZM_ROW_RES3D:
        p = ps(p, end, "< ");
        if (c->res3d < 0) {
            p = ps(p, end, "AUTO (FPS DINAMICO)");
        } else {
            p = pu(p, end, (unsigned)c->res3d);
            p = ps(p, end, "% (");
            p = pu(p, end, (unsigned)((480 * c->res3d) / 100));
            p = ps(p, end, "P)");
        }
        p = ps(p, end, " >");
        break;
    case ZM_ROW_UPSCALE:
        p = ps(p, end, c->upscale ? "< NEAREST (PS1) >" : "< LINEAR (SUAVE) >");
        break;
    case ZM_ROW_DYNRES:
        p = ps(p, end, "< ");
        p = pu(p, end, (unsigned)c->dynres);
        p = ps(p, end, "% (");
        p = pu(p, end, (unsigned)((640 * c->dynres) / 100));
        p = ps(p, end, "X");
        p = pu(p, end, (unsigned)((480 * c->dynres) / 100));
        p = ps(p, end, ") >");
        break;
    case ZM_ROW_DRAWDIST:
        p = ps(p, end, "< ");
        p = pu(p, end, (unsigned)c->drawdist);
        p = ps(p, end, c->drawdist == 100 ? "% (DC CHEIO) >" : "% >");
        break;
    case ZM_ROW_FILTER:
        p = ps(p, end, c->filter ? "< NEAREST (PS1) >" : "< LINEAR >");
        break;
    case ZM_ROW_BPP:
        if (c->bpp == 4) p = ps(p, end, "< 4 BPP CLUT16 PS1 >");
        else if (c->bpp == 8) p = ps(p, end, "< 8 BPP CLUT256 >");
        else if (c->bpp == 16) p = ps(p, end, "< 16 BPP (565) >");
        else p = ps(p, end, "< 32 BPP (RGBA8) >");
        if (c->bpp != zstrip_loaded_bpp()) {
            p = ps(p, end, " *LOAD");
        }
        break;
    case ZM_ROW_FASTALPHA:
        p = ps(p, end, c->fastalpha ? "< ON (1-BIT PS1) >" : "< OFF (GL BLEND) >");
        break;
    case ZM_ROW_DITHER:
        p = ps(p, end, c->dither ? "< ON (PADRAO) >" : "< OFF (BANDAS PS1) >");
        break;
    case ZM_ROW_WOBBLE:
        if (c->wobble == 2) p = ps(p, end, "< FORTE (GTE) >");
        else if (c->wobble == 1) p = ps(p, end, "< SUAVE (GTE) >");
        else p = ps(p, end, "< OFF >");
        break;
    case ZM_ROW_WELD:
        p = ps(p, end, c->weld ? "< ON (SUAVE DC) >" : "< OFF (RIGIDO PS1) >");
        break;
    case ZM_ROW_ANIM:
        if (c->anim == 2) p = ps(p, end, "< PASSOS PS1 (T=0) >");
        else if (c->anim == 1) p = ps(p, end, "< LINEAR Q16 >");
        else p = ps(p, end, "< Q16 + SPLINE >");
        break;
    case ZM_ROW_LANTERN:
        p = ps(p, end, c->lantern ? "< ON (PALETAS DC) >" : "< LAMBERT LEVE >");
        break;
    case ZM_ROW_WIDE:
        p = ps(p, end, c->wide ? "< 16:9 ANAMORFICO >" : "< 4:3 PADRAO >");
        break;
    case ZM_ROW_FPS:
        p = ps(p, end, c->fps60 ? "< 60 FPS DINAMICO >" : "< 30 FPS PADRAO DC >");
        break;
    case ZM_ROW_DLC:
        switch (c->dlc) {
        case 1: p = ps(p, end, "< NATAL 1999 (509) >"); break;
        case 2: p = ps(p, end, "< HALLOWEEN (505) >"); break;
        case 3: p = ps(p, end, "< SAMBA GP (511) >"); break;
        case 4: p = ps(p, end, "< Y2K 2000 (510) >"); break;
        case 5: p = ps(p, end, "< US LAUNCH (501) >"); break;
        case 6: p = ps(p, end, "< MISSAO SONIC 504 >"); break;
        case 7: p = ps(p, end, "< MISSAO KNUCK 506 >"); break;
        case 8: p = ps(p, end, "< MISSAO TAILS 508 >"); break;
        default: p = ps(p, end, "< DO CARTAO VMU >"); break;
        }
        break;
    case ZM_ROW_SUPER:
        if (c->supersonic == 2) p = ps(p, end, "< SEMPRE ATIVO >");
        else if (c->supersonic == 1) p = ps(p, end, "< 50 ANEIS + B AR >");
        else p = ps(p, end, "< DESATIVADO >");
        break;
    case ZM_ROW_LANG:
        if (c->lang == 3) p = ps(p, end, "< ESPANHOL (ES) >");
        else if (c->lang == 2) p = ps(p, end, "< INGLES (EN) >");
        else if (c->lang == 1) p = ps(p, end, "< PORTUGUES BR >");
        else p = ps(p, end, "< JAPONES ORIG. >");
        break;
    case ZM_ROW_VOICE:
        p = ps(p, end, c->voice ? "< INGLES >" : "< JAPONES ORIG. >");
        break;
    case ZM_ROW_TEX:
        if (c->tex == 3) p = ps(p, end, "< PORTUGUES BR >");
        else if (c->tex == 2) p = ps(p, end, "< INGLES (US) >");
        else if (c->tex == 1) p = ps(p, end, "< JAPONES ORIG. >");
        else {
            int pk = ztex_resolve(0, c->lang, c->voice);

            p = ps(p, end, pk == ZTEX_PT ? "< AUTO: PT-BR >" : (pk == ZTEX_EN ? "< AUTO: INGLES >" : "< AUTO: JAPONES >"));
        }
        break;
    case ZM_ROW_VMU:
        if (c->vmu == 3) p = ps(p, end, "< LCD GRANDE 3X >");
        else if (c->vmu == 2) p = ps(p, end, "< BACKLIT VERDE 2X >");
        else if (c->vmu == 1) p = ps(p, end, "< LCD CLASSICO 2X >");
        else p = ps(p, end, "< OFF >");
        break;
    case ZM_ROW_FREECAM:
        if (c->freecam == 2) p = ps(p, end, "< ON (INVERTIDO) >");
        else if (c->freecam == 1) p = ps(p, end, "< ON (NORMAL) >");
        else p = ps(p, end, "< OFF >");
        break;
    case ZM_ROW_PROF:
        if (c->prof == 3) p = ps(p, end, "< PAINEL + LOG >");
        else if (c->prof == 2) p = ps(p, end, "< BARRA TOPO (2) >");
        else if (c->prof == 1) p = ps(p, end, "< PAINEL (1) >");
        else p = ps(p, end, "< OFF >");
        break;
    case ZM_ROW_SUBMENU:
        p = ps(p, end, "[ ABRIR PAGINA 2/2 (A/L/R) > ]");
        break;
    default:
        p = ps(p, end, "[ GRAVAR UDATA/GFX.CFG E VOLTAR ]");
        break;
    }
    *p = 0;
}

static void format_feat_row_value(int row, const struct zgfx_cfg *c, char *out, char *end)
{
    char *p = out;

    switch (row) {
    case ZF_ROW_PRESET:
        switch (menu_feat_preset) {
        case 1: p = ps(p, end, "< TUDO PADRAO DC >"); break;
        case 2: p = ps(p, end, "< RECOMENDADO ZEEBO >"); break;
        case 3: p = ps(p, end, "< MAXIMO FPS (OFF) >"); break;
        default: p = ps(p, end, "< PERSONALIZADO >"); break;
        }
        break;
    case ZF_ROW_FOOTPRINTS:
        if (c->feat[0] == 2) p = ps(p, end, "< OFF >");
        else if (c->feat[0] == 1) p = ps(p, end, "< SO PLAYER 1 >");
        else p = ps(p, end, "< ON (PADRAO DC) >");
        break;
    case ZF_ROW_PARTNER_AI:
        if (c->feat[1] == 2) p = ps(p, end, "< OFF SOLO (2P OK) >");
        else if (c->feat[1] == 1) p = ps(p, end, "< LEVE FORA TELA >");
        else p = ps(p, end, "< COMPLETA (DC) >");
        break;
    case ZF_ROW_FLORA_FAUNA:
        if (c->feat[2] == 2) p = ps(p, end, "< OFF >");
        else if (c->feat[2] == 1) p = ps(p, end, "< ESTATICO (SEM CPU) >");
        else p = ps(p, end, "< ON (PADRAO DC) >");
        break;
    case ZF_ROW_WEATHER:
        if (c->feat[3] == 2) p = ps(p, end, "< OFF >");
        else if (c->feat[3] == 1) p = ps(p, end, "< METADE (50%) >");
        else p = ps(p, end, "< ON (PADRAO DC) >");
        break;
    case ZF_ROW_CROWDS:
        if (c->feat[4] == 2) p = ps(p, end, "< OFF (DICAS OK) >");
        else if (c->feat[4] == 1) p = ps(p, end, "< METADE (50%) >");
        else p = ps(p, end, "< ON (PADRAO DC) >");
        break;
    case ZF_ROW_MIRRORS_WATER:
        if (c->feat[5] == 2) p = ps(p, end, "< OFF >");
        else if (c->feat[5] == 1) p = ps(p, end, "< SIMPLES (PLANO) >");
        else p = ps(p, end, "< ON (PADRAO DC) >");
        break;
    case ZF_ROW_SHADOWS:
        if (c->feat[6] == 2) p = ps(p, end, "< OFF >");
        else if (c->feat[6] == 1) p = ps(p, end, "< SO PLAYER >");
        else p = ps(p, end, "< ON (PADRAO DC) >");
        break;
    case ZF_ROW_FX_GLARE:
        if (c->feat[7] == 2) p = ps(p, end, "< OFF >");
        else if (c->feat[7] == 1) p = ps(p, end, "< LEVE (50%) >");
        else p = ps(p, end, "< ON (PADRAO DC) >");
        break;
    case ZF_ROW_DEBUG_SPAWN:
        p = ps(p, end, c->debug_spawn ? "< ON (INICIO DA FASE) >" : "< OFF (0,0,0 ORIG. DC) >");
        break;
    case ZF_ROW_BACK:
        p = ps(p, end, "[ < VOLTAR PARA GRAFICOS & QOL ]");
        break;
    default:
        p = ps(p, end, "[ GRAVAR UDATA/GFX.CFG E VOLTAR ]");
        break;
    }
    *p = 0;
}

void zvmu_pip_draw(void)
{
    extern int game_mode __attribute__((weak));
    static unsigned last_seq = 0xffffffffu;
    static unsigned last_tex;
    static int last_mode = -1;
    unsigned seq = 0;
    const unsigned char *bits = zvmu_lcd_peek ? zvmu_lcd_peek(&seq) : 0;
    unsigned tex;
    int mode = zstrip_vmu_mode();
    int scale, sw, sh, x0, y0;

    if (bits == 0 || mode <= 0) {
        return;
    }
    /* Oculta o PIP nas telas de menu principal (ava_vmssel Port D, ava_filesel, ava_option) */
    if (&game_mode != 0 && (game_mode == 10 || game_mode == 11)) {
        return;
    }
    tex = ensure_atlas();
    if (tex == 0) {
        return;
    }
    if (seq != last_seq || mode != last_mode || tex != last_tex) {
        static unsigned char rgba[48 * 32 * 4];
        unsigned char bg_r, bg_g, bg_b, fg_r, fg_g, fg_b;
        int i, b;

        if (mode == 2) { /* Backlit verde/ciano */
            bg_r = 16;  bg_g = 40;  bg_b = 34;
            fg_r = 110; fg_g = 255; fg_b = 180;
        } else { /* LCD classico esverdeado do Dreamcast */
            bg_r = 166; bg_g = 182; bg_b = 152;
            fg_r = 20;  fg_g = 32;  fg_b = 36;
        }
        for (i = 0; i < 192; i++) {
            unsigned char byte = bits[i];

            for (b = 0; b < 8; b++) {
                int lit = (byte & (0x80u >> b)) != 0;
                unsigned char *px = &rgba[(i * 8 + b) * 4];

                px[0] = lit ? fg_r : bg_r;
                px[1] = lit ? fg_g : bg_g;
                px[2] = lit ? fg_b : bg_b;
                px[3] = 242;
            }
        }
        zstrip_hud_tex_sub48x32(rgba);
        last_seq = seq;
        last_mode = mode;
        last_tex = tex;
    }

    scale = (mode == 3) ? 3 : 2;
    sw = 48 * scale;
    sh = 32 * scale;
    x0 = 640 - sw - 14;
    y0 = 480 - sh - 14;

    hud_nv = 0;
    /* Moldura estilo carcaça branca/azulada da VMU do Dreamcast + etiqueta VMU */
    fill_rect(x0 - 5, y0 - 13, sw + 10, sh + 18, 0xD8DCE2EAu);
    fill_rect(x0 - 4, y0 - 12, sw + 8, sh + 16, 0xE6222C3Cu);
    draw_str(x0 + 2, y0 - 10, "SEGA VMU", mode == 2 ? 0xFF69F0AEu : 0xFF90CAF9u);
    emit_quad_uv(x0, y0, sw, sh, 0, 32, 48, 64, 0xFFFFFFFFu);
    zstrip_hud_submit(tex, hud_xy, hud_uv, hud_rgba, hud_nv);
}

void zmenu_draw(unsigned now_ms)
{
    static const char *const labels[ZM_ROWS] = {
        "PERFIL RAPIDO",
        "RES 3D (HUD 480P)",
        "FILTRO UPSCALE 3D",
        "ESCALA TELA (EGL)",
        "DRAW DISTANCE",
        "FILTRO TEXTURA",
        "TEXTURAS BPP",
        "FAST ALPHA (PS1)",
        "DITHERING GL",
        "GTE WOBBLE (PS1)",
        "SOLDA MEMBROS",
        "ANIMACAO CORPO",
        "LUZ LANTERN (DC)",
        "TELA WIDESCREEN",
        "TAXA DE QUADROS",
        "DLC SAZONAL 1999",
        "SUPER SONIC (FASES)",
        "IDIOMA LEGENDAS",
        "VOZES",
        "PACOTE TEXTURAS",
        "TELA VMU (PIP)",
        "CAMERA DIR. 360",
        "PROFILER HUD",
        "EFEITOS FASE & CPU",
        "SALVAR E FECHAR",
    };
    static const char *const feat_labels[ZF_ROWS] = {
        "PERFIL DE FASE / CPU",
        "PEGADAS E TRILHAS",
        "IA PARCEIRO (TAILS)",
        "FAUNA E VEGETACAO",
        "CLIMA E PARTICULAS",
        "MULTIDAO E TRAFEGO",
        "ESPELHOS E ONDAS CPU",
        "SOMBRAS PROJETADAS",
        "FLARES, POEIRA/BRILHO",
        "SPAWN LIVRE (DEBUG)",
        "PAGINA PRINCIPAL",
        "SALVAR E FECHAR",
    };
    unsigned tex = ensure_atlas();
    int x0 = 68, y0 = 4, w = 504, h = 472;
    int r, ry;
    char val[48];

    if (tex == 0) {
        return;
    }
    hud_nv = 0;

    if (!menu_open) {
        if (menu_toast_until != 0) {
            if ((int)(menu_toast_until - now_ms) <= 0) {
                menu_toast_until = 0;
                return;
            }
            fill_rect(12, 450, 276, 18, 0xDF0B1320u);
            fill_rect(12, 450, 3, 18, menu_toast_kind == 1 ? 0xFF00E676u : 0xFFFFB74Du);
            draw_str(22, 455,
                     menu_toast_kind == 1 ? "SALVO EM UDATA/GFX.CFG (SEM RESET)"
                                          : "ALTERACOES REVERTIDAS",
                     menu_toast_kind == 1 ? 0xFFB9F6CAu : 0xFFFFE082u);
            zstrip_hud_submit(tex, hud_xy, hud_uv, hud_rgba, hud_nv);
        }
        return;
    }

    /* Painel escuro translucido: permite ver a cena 3D mudando ao vivo atras! */
    fill_rect(x0 - 2, y0 - 2, w + 4, h + 4, 0xCC26C6DAu);
    fill_rect(x0, y0, w, h, 0xDF0A101Au);
    fill_rect(x0, y0, w, 21, 0xF0122238u);
    draw_str(x0 + 12, y0 + 6,
             menu_page == 1 ? "SA1 ZEEBO - EFEITOS DE FASE & CPU [PAG 2/2 | L/R]"
                            : "SA1 ZEEBO - CONFIGURACAO AO VIVO [PAG 1/2 | L/R]",
             0xFF80DEEAu);

    if (menu_page == 1) {
        ry = y0 + 28;
        for (r = 0; r < ZF_ROWS; r++, ry += 26) {
            int sel = (r == menu_row);
            unsigned lbl_col = sel ? 0xFFFFFFFFu : 0xFFB0BEC5u;
            unsigned val_col = sel ? 0xFF40C4FFu : 0xFFCFD8DCu;

            if (r == ZF_ROW_BACK) {
                ry += 8;
            }
            if (sel) {
                fill_rect(x0 + 8, ry - 3, w - 16, 18, 0xE81B3654u);
                fill_rect(x0 + 8, ry - 3, 4, 18, 0xFF00E5FFu);
            }
            format_feat_row_value(r, &menu_cfg, val, val + sizeof(val) - 1);
            if (r == ZF_ROW_SAVE) {
                draw_str(x0 + 18, ry + 2, feat_labels[r], sel ? 0xFF69F0AEu : 0xFF81C784u);
                draw_str(x0 + 196, ry + 2, val, sel ? 0xFFFFFFFFu : 0xFFA5D6A7u);
            } else if (r == ZF_ROW_BACK) {
                draw_str(x0 + 18, ry + 2, feat_labels[r], sel ? 0xFFFFD54Fu : 0xFFFFE082u);
                draw_str(x0 + 196, ry + 2, val, sel ? 0xFFFFFFFFu : 0xFFFFECB3u);
            } else {
                draw_str(x0 + 18, ry + 2, feat_labels[r], lbl_col);
                draw_str(x0 + 216, ry + 2, val, val_col);
            }
        }
    } else {
        ry = y0 + 23;
        for (r = 0; r < ZM_ROWS; r++, ry += 16) {
            int sel = (r == menu_row);
            unsigned lbl_col = sel ? 0xFFFFFFFFu : 0xFFB0BEC5u;
            unsigned val_col = sel ? 0xFF40C4FFu : 0xFFCFD8DCu;

            if (r == ZM_ROW_SAVE) {
                ry += 2;
            }
            if (sel) {
                fill_rect(x0 + 8, ry - 2, w - 16, 15, 0xE81B3654u);
                fill_rect(x0 + 8, ry - 2, 4, 15, 0xFF00E5FFu);
            }
            format_row_value(r, &menu_cfg, val, val + sizeof(val) - 1);
            if (r == ZM_ROW_SAVE) {
                draw_str(x0 + 18, ry + 2, labels[r], sel ? 0xFF69F0AEu : 0xFF81C784u);
                draw_str(x0 + 196, ry + 2, val, sel ? 0xFFFFFFFFu : 0xFFA5D6A7u);
            } else if (r == ZM_ROW_SUBMENU) {
                draw_str(x0 + 18, ry + 2, labels[r], sel ? 0xFFFFD54Fu : 0xFFFFE082u);
                draw_str(x0 + 206, ry + 2, val, sel ? 0xFFFFFFFFu : 0xFFFFECB3u);
            } else {
                if (r == ZM_ROW_BPP && menu_cfg.bpp != zstrip_loaded_bpp()) {
                    val_col = 0xFFFFD54Fu;
                }
                draw_str(x0 + 18, ry + 2, labels[r], lbl_col);
                draw_str(x0 + 216, ry + 2, val, val_col);
            }
        }
    }

    fill_rect(x0, y0 + h - 30, w, 30, 0xF00D1826u);
    draw_str(x0 + 12, y0 + h - 24,
             "CIMA/BAIXO: ITEM   ESQ/DIR/A: MUDAR   L/R: TROCAR PAG   B/START: SALVAR",
             0xFF90CAF9u);
    draw_str(x0 + 12, y0 + h - 12,
             menu_page == 1 ? "X: PAG. ANTERIOR   EFEITOS MUDAM AO VIVO SEM AFETAR PUZZLES/HISTORIA"
                            : "X: CANCELAR   L+R+BAIXO(3S) OU *: FECHAR   (*LOAD = PROX. CARGA)",
             0xFF80CBC4u);

    zstrip_hud_submit(tex, hud_xy, hud_uv, hud_rgba, hud_nv);
}
