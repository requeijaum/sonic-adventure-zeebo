/* sa1_trace: traco por passo logico da demo de pad gravado (SA1TRACE v1). So compila com
 * -DSA1_TRACE. Ganchos: trace_step() no fim de stage_run_step(); contadores de rand em
 * sdk/runtime/rand.c; entrada da demo forcada em progress/title.c. Leitura apenas: nao chama
 * rand, pad_scan nem aloca, e nao faz conta de ponto flutuante (floats saem como bits). */
#ifdef SA1_TRACE
#include <ninja.h>
#include <sg_xpt.h>

#include "camera/camera.h"
#include "player/player.h"
#include "progress/demo.h"
#include "progress/recorder.h"
#include "stage/stage.h"
#include "system/frame.h"
#include "system/pad.h"
#include "system/task.h"

#include "sa1_trace_core.h"

#ifndef SA1_TRACE_TARGET
#define SA1_TRACE_TARGET "UNKNOWN"
#endif
#ifndef SA1_TRACE_COMMIT
#define SA1_TRACE_COMMIT "unknown"
#endif
#ifndef SA1_TRACE_FLAGS
#define SA1_TRACE_FLAGS "none"
#endif
#ifndef SA1_TRACE_IMAGE
#define SA1_TRACE_IMAGE "n/a"
#endif
#ifndef SA1_TRACE_EMU
#define SA1_TRACE_EMU "unknown"
#endif
#ifndef SA1_TRACE_CONTROLS
#define SA1_TRACE_CONTROLS "none"
#endif
#ifndef SA1_TRACE_LEVEL
#define SA1_TRACE_LEVEL 0
#endif

/* cada alvo fornece o transporte: PC (arquivo), ZEEBO (DBGPRINTF), DC (SCIF) */
extern void sa1_trace_out(const char *line, int len);

extern unsigned trace_rand_calls;
extern unsigned trace_srand_calls;
extern unsigned trace_rand_last;
extern unsigned trace_rand_site;

enum { TS_IDLE, TS_RUN, TS_DONE };

static int ts_state = TS_IDLE;
static unsigned ts_seq;
static unsigned ts_hash;
static unsigned ts_frame;

static unsigned bits(const void *p)
{
    unsigned v;
    unsigned char *d = (unsigned char *)&v;
    const unsigned char *s = (const unsigned char *)p;

    d[0] = s[0];
    d[1] = s[1];
    d[2] = s[2];
    d[3] = s[3];
    return v;
}

static void emit(const char *buf, int len)
{
    if (len > 0) {
        sa1_trace_out(buf, len);
    }
}

static void trace_header(void)
{
    char b[96];
    unsigned hi;
    unsigned lo;
    unsigned n = 0;
    const struct pad_sample *s = DEMO_RECORDING;

    while (s[n].on != PAD_SAMPLE_END && n < 20000) {
        n++;
    }
    n = (n + 1) * (unsigned)sizeof(struct pad_sample);
    trace_fnv64((const unsigned char *)DEMO_RECORDING, n, &hi, &lo);
    emit(b, trace_format_kv(b, sizeof b, "SA1TRACE", "v1"));
    emit(b, trace_format_kv(b, sizeof b, "target", SA1_TRACE_TARGET));
    emit(b, trace_format_kv(b, sizeof b, "commit", SA1_TRACE_COMMIT));
    emit(b, trace_format_kv(b, sizeof b, "flags", SA1_TRACE_FLAGS));
    emit(b, trace_format_kv(b, sizeof b, "image", SA1_TRACE_IMAGE));
    emit(b, trace_format_kv(b, sizeof b, "emu", SA1_TRACE_EMU));
    emit(b, trace_format_dec(b, sizeof b, "demo", (unsigned)((demo_next + 11) % 12)));
    emit(b, trace_format_dec(b, sizeof b, "stage", (unsigned)STAGE_OF(stage_get_stage_act())));
    emit(b, trace_format_dec(b, sizeof b, "act", (unsigned)(stage_get_stage_act() & 0xff)));
    emit(b, trace_format_dec(b, sizeof b, "char", (unsigned)get_character()));
    emit(b, trace_format_dec(b, sizeof b, "rec_size", n));
    emit(b, trace_format_hex64(b, sizeof b, "rec_hash", hi, lo));
    emit(b, trace_format_dec(b, sizeof b, "level", SA1_TRACE_LEVEL));
    emit(b, trace_format_kv(b, sizeof b, "controls", SA1_TRACE_CONTROLS));
}

/* S-level probe: "P seq=<step to come> tag=<name> v=<hex words>". Only PROBE_STEPS steps of a
 * session, from trace_probe_from, are probed, so a probe costs nothing in a long run. Meant for localising a divergence that
 * the T lines already found: the same probes sit in every target's build of the same source. */
#ifndef SA1_TRACE_PROBE_STEPS
#define SA1_TRACE_PROBE_STEPS 2
#endif
unsigned trace_probe_steps = SA1_TRACE_PROBE_STEPS;

/* the first probed step: SA1_TRACE_PROBE_FROM at build time (ZEEBO: TRACE_PROBE_FROM=N), and on the PC the
 * environment's SA1_TRACE_PROBE_FROM, which sa1_trace_native.c sets before the game starts */
#ifndef SA1_TRACE_PROBE_FROM
#define SA1_TRACE_PROBE_FROM 0
#endif
unsigned trace_probe_from = SA1_TRACE_PROBE_FROM;

void trace_probe(const char *tag, int n, const unsigned *w)
{
    static const char hex[] = "0123456789abcdef";
    char line[TRACE_LINE_MAX];
    int len = 0, i, sh;
    unsigned seq = ts_seq;

    if (ts_state != TS_RUN || seq < trace_probe_from || seq >= trace_probe_from + trace_probe_steps) {
        return;
    }
    line[len++] = 'P';
    line[len++] = ' ';
    line[len++] = 's';
    line[len++] = '=';
    line[len++] = (char)('0' + seq % 10);
    line[len++] = ' ';
    for (i = 0; tag[i] && len < 40; i++) {
        line[len++] = tag[i];
    }
    for (i = 0; i < n && len < TRACE_LINE_MAX - 12; i++) {
        line[len++] = ' ';
        for (sh = 28; sh >= 0; sh -= 4) {
            line[len++] = hex[(w[i] >> sh) & 15];
        }
    }
    line[len++] = '\n';
    emit(line, len);
}

/* a probe outside the window, for what a stage computes once, before the step that shows a divergence: \"P s=A\",
 * the first 3000 lines of a session. a probe of the build that localises a divergence, never in a long run */
void trace_probe_any(const char *tag, int n, const unsigned *w)
{
    static const char hex[] = "0123456789abcdef";
    static unsigned count;
    char line[TRACE_LINE_MAX];
    int len = 0, i, sh;

    if (ts_state != TS_RUN || count >= 3000) {
        return;
    }
    count++;
    line[len++] = 'P';
    line[len++] = ' ';
    line[len++] = 's';
    line[len++] = '=';
    line[len++] = 'A';
    line[len++] = ' ';
    for (i = 0; tag[i] && len < 40; i++) {
        line[len++] = tag[i];
    }
    for (i = 0; i < n && len < TRACE_LINE_MAX - 12; i++) {
        line[len++] = ' ';
        for (sh = 28; sh >= 0; sh -= 4) {
            line[len++] = hex[(w[i] >> sh) & 15];
        }
    }
    line[len++] = '\n';
    emit(line, len);
}

/* the same, for what a stage makes as it loads, before any step runs: "P s=L", the first 3000 only, so that the
 * lines of the PC and of the Zeebo line up by order */
void trace_probe_load(const char *tag, int n, const unsigned *w)
{
    static const char hex[] = "0123456789abcdef";
    static unsigned count;
    char line[TRACE_LINE_MAX];
    int len = 0, i, sh;

    if (count >= 3000) {
        return;
    }
    count++;
    line[len++] = 'P';
    line[len++] = ' ';
    line[len++] = 's';
    line[len++] = '=';
    line[len++] = 'L';
    line[len++] = ' ';
    for (i = 0; tag[i] && len < 40; i++) {
        line[len++] = tag[i];
    }
    for (i = 0; i < n && len < TRACE_LINE_MAX - 12; i++) {
        line[len++] = ' ';
        for (sh = 28; sh >= 0; sh -= 4) {
            line[len++] = hex[(w[i] >> sh) & 15];
        }
    }
    line[len++] = '\n';
    emit(line, len);
}

void trace_step(void)
{
    struct trace_rec r;
    char line[TRACE_LINE_MAX + 8];
    struct task *t;
    struct task_work *w;
    struct task_motion *m;
    int n;

    if (!(recording_on && recording_kind == RECORDING_PLAY &&
          recording_mode == RECORDER_PLAY && demo_event < 0)) {
        if (ts_state == TS_RUN) {
            /* o passo em que a gravacao acabou: pad_scan leu o marcador de fim */
            n = trace_format_end(line, sizeof line, ts_seq,
                                 (unsigned)(recording_next - DEMO_RECORDING) - 1u, ts_hash);
            emit(line, n);
            /* the next recorded demo of the attract loop opens a session of its own */
            ts_state = TS_IDLE;
        }
        return;
    }
    if (ts_state == TS_IDLE) {
        trace_header();
        trace_srand_calls = 0; /* rs counts the srand calls of this session */
        ts_state = TS_RUN;
        ts_seq = 0;
        ts_hash = 0;
        ts_frame = 0;
    }
    if (ts_state != TS_RUN) {
        return;
    }
    t = player_get_task(0);
    if (t == NULL || t->work == NULL || t->motion == NULL || camera_work == NULL) {
        return;
    }
    w = t->work;
    m = t->motion;
    r.seq = ts_seq;
    r.smp = (unsigned)(recording_next - DEMO_RECORDING) - 1u;
    r.on = per_info[0]->on;
    r.l = per_info[0]->l;
    r.r = per_info[0]->r;
    r.x = per_info[0]->x1;
    r.y = per_info[0]->y1;
    r.p[0] = bits(&w->pos.x);
    r.p[1] = bits(&w->pos.y);
    r.p[2] = bits(&w->pos.z);
    r.a[0] = (unsigned)w->ang.x;
    r.a[1] = (unsigned)w->ang.y;
    r.a[2] = (unsigned)w->ang.z;
    r.v[0] = bits(&m->speed.x);
    r.v[1] = bits(&m->speed.y);
    r.v[2] = bits(&m->speed.z);
    r.md = (unsigned)w->mode & 0xff;
    r.sm = (unsigned)w->submode & 0xff;
    r.fl = (unsigned)w->flags & 0xffff;
    r.c[0] = bits(&camera_work->pos.x);
    r.c[1] = bits(&camera_work->pos.y);
    r.c[2] = bits(&camera_work->pos.z);
    r.c[3] = (unsigned)camera_work->ang.x;
    r.c[4] = (unsigned)camera_work->ang.y;
    r.c[5] = (unsigned)camera_work->ang.z;
    r.rn = trace_rand_calls;
    r.rs = trace_srand_calls;
    r.rl = trace_rand_last & 0xffff;
    if (frame_step == 0) {
        ts_frame++;
    }
    r.f = ts_frame;
    r.fs = (unsigned)frame_step;
    r.ex = frame_step >= frame_step_count ? 1u : 0u;
    r.rt = trace_rand_site;
    ts_hash = trace_hash_step(ts_hash, &r);
    n = trace_format_step(line, sizeof line, &r, ts_hash);
    emit(line, n);
    ts_seq++;
}

#endif /* SA1_TRACE */
