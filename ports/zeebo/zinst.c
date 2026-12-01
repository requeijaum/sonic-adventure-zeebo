/* instrumentação por log: desempenho (tperf), estado do jogo (tjogo) e texturas (ttex).
 *
 * Cada relatório roda na janela de 2 s do vprof_report e imprime em decimal (zlogd) só o que
 * mudou. Os contadores são alimentados por zgame_step (modo), ztexture.c (texturas) e app.c
 * (quadros). Tudo em inteiro: o ARM11 do Zeebo não tem VFP. */

#include <AEEStdLib.h>

#include "zstrip.h"

extern void zlogd(const char *what, const char *name, int value);

unsigned zinst_ms(void)
{
    return (unsigned)GETUPTIMEMS();
}

/* --- tprs: descompressao PRS dos arquivos do disco ----------------------------------- */

extern unsigned zprs_calls, zprs_out, zprs_ms, zprs_skipped;

void zinst_prs_report(void)
{
    static unsigned pc, po, pm, ps;

    if (zprs_calls != pc || zprs_skipped != ps) {
        zlogd("tprs", "arquivos descomprimidos (total)", (int)zprs_calls);
        zlogd("tprs", "binarios SH-4 pulados (total)", (int)zprs_skipped);
        zlogd("tprs", "KB descomprimidos (total)", (int)(zprs_out >> 10));
        zlogd("tprs", "ms descomprimindo (total)", (int)zprs_ms);
        zlogd("tprs", "KB/s medio (total)", zprs_ms != 0 ? (int)((zprs_out >> 10) * 1000u / zprs_ms) : 0);
        zlogd("tprs", "ms na janela", (int)(zprs_ms - pm));
        zlogd("tprs", "KB na janela", (int)((zprs_out - po) >> 10));
        pc = zprs_calls;
        po = zprs_out;
        pm = zprs_ms;
        ps = zprs_skipped;
    }
}

/* --- tperf: tempo de quadro e onde a janela foi gasta --------------------------------- */

static uint32 pf_last;
static uint32 pf_min = 0xffffffffu, pf_max, pf_sum, pf_n, pf_slow100, pf_slow250;
static uint32 pf_h2, pf_h3, pf_h4; /* quadros de ate 36 ms (2 vsyncs), 37-55 ms (3) e acima (4+) */

/* um quadro apresentado (vprof_report) */
void zinst_frame(void)
{
    uint32 now = GETUPTIMEMS();

    if (pf_last != 0) {
        uint32 dt = now - pf_last;

        if (dt < pf_min) {
            pf_min = dt;
        }
        if (dt > pf_max) {
            pf_max = dt;
        }
        pf_sum += dt;
        pf_n++;
        pf_slow100 += dt > 100;
        pf_slow250 += dt > 250;
        pf_h2 += dt <= 36;
        pf_h3 += dt > 36 && dt <= 55;
        pf_h4 += dt > 55;
    }
    pf_last = now;
}

/* game/gl/swap: ms da janela em cada parte; window: duração da janela em ms */
void zinst_perf_report(unsigned game, unsigned gl, unsigned swap, unsigned window)
{
    static int prev[8];
    int now[8], i;
    static const char *const names[8] = {"quadro minimo (ms)", "quadro medio (ms)",
                                         "quadro maximo (ms)", "quadros acima de 100 ms",
                                         "quadros acima de 250 ms", "jogo (% da janela)",
                                         "gl (% da janela)", "swap (% da janela)"};

    if (pf_n == 0 || window == 0) {
        return;
    }
    now[0] = (int)pf_min;
    now[1] = (int)(pf_sum / pf_n);
    now[2] = (int)pf_max;
    now[3] = (int)pf_slow100;
    now[4] = (int)pf_slow250;
    now[5] = (int)(game * 100u / window);
    now[6] = (int)(gl * 100u / window);
    now[7] = (int)(swap * 100u / window);
    /* min, medio e maximo mudam quase sempre: imprime todos, uma linha de cada, por janela;
     * os acima de 100/250 ms só quando mudam */
    for (i = 0; i < 8; i++) {
        if (i < 3 || i >= 5 || now[i] != prev[i]) {
            zlogd("tperf", names[i], now[i]);
        }
        prev[i] = now[i];
    }
    zlogd("tperf", "quadros de 2 vsyncs (<=36 ms) na janela", (int)pf_h2);
    zlogd("tperf", "quadros de 3 vsyncs (37-55 ms) na janela", (int)pf_h3);
    zlogd("tperf", "quadros de 4+ vsyncs (>55 ms) na janela", (int)pf_h4);
    pf_min = 0xffffffffu;
    pf_max = pf_sum = pf_n = pf_slow100 = pf_slow250 = 0;
    pf_h2 = pf_h3 = pf_h4 = 0;
}

/* --- tjogo: quanto tempo cada modo do jogo dura ------------------------------------- */

static const char *mode_name(int m)
{
    switch (m) {
    case 0:  return "BOOT";
    case 1:  return "LOGO";
    case 2:  return "TITLE";
    case 3:  return "STAGE_SELECT";
    case 4:  return "ACTION";
    case 5:  return "FIELD";
    case 8:  return "MOVIE";
    case 9:  return "TRIAL";
    case 10: return "MENU";
    case 11: return "MENU_RUN";
    case 14: return "SUMMARY";
    case 15: return "SUMMARY_RUN";
    case 16: return "TUTORIAL";
    case 17: return "TUTORIAL_RUN";
    case 18: return "STAFF_ROLL";
    case 19: return "STAFF_ROLL_RUN";
    default: return "?";
    }
}

static char *put_s(char *d, const char *s)
{
    while (*s != 0) {
        *d++ = *s++;
    }
    return d;
}

/* "prefixo NOME sufixo" num buffer: zlogd só aceita o nome pronto */
static const char *mode_label(char *buf, const char *pre, int m, const char *suf)
{
    char *d = buf;

    d = put_s(d, pre);
    d = put_s(d, mode_name(m));
    d = put_s(d, suf);
    *d = 0;
    return buf;
}

static int mode_cur = -1;
static unsigned mode_since_ms, mode_since_frame, boot_ms;
static int mode_visits[20];

/* o modo mudou (ou é o primeiro): frames é o contador de quadros do jogo até agora */
void zinst_mode(int mode, unsigned frames, int movie_request_now)
{
    char buf[48];
    unsigned now = (unsigned)GETUPTIMEMS();

    if (boot_ms == 0) {
        boot_ms = now;
    }
    if (mode_cur >= 0) {
        zlogd("tjogo", mode_label(buf, "saiu do modo ", mode_cur, ": ms"), (int)(now - mode_since_ms));
        zlogd("tjogo", mode_label(buf, "saiu do modo ", mode_cur, ": quadros"),
              (int)(frames - mode_since_frame));
    }
    zlogd("tjogo", mode_label(buf, "entrou no modo ", mode, " (ms desde o inicio)"),
          (int)(now - boot_ms));
    if (mode >= 0 && mode < 20) {
        mode_visits[mode]++;
        if (mode_visits[mode] > 1) {
            zlogd("tjogo", mode_label(buf, "modo ", mode, ": visitas"), mode_visits[mode]);
        }
    }
    if (mode == 8) { /* GAME_MODE_MOVIE: qual filme */
        zlogd("tjogo", "filme pedido (movie_request)", movie_request_now);
    }
    mode_cur = mode;
    mode_since_ms = now;
    mode_since_frame = frames;
}

/* contexto fino de cena/cutscene e sentinela de softlock em eventos */
static int sc_stage = -2, sc_act = -2, sc_char = -2, sc_demo = -1;
static int ev_running, ev_last_ovl = -1, ev_warn_stage;
static unsigned ev_since_ms, ev_since_frame, ev_progress_ms, ev_voices;

void zinst_note_event_ovl(int ev_id)
{
    ev_last_ovl = ev_id;
    ev_progress_ms = (unsigned)GETUPTIMEMS();
    ev_warn_stage = 0;
}

void zinst_note_voice(int flid)
{
    (void)flid;
    ev_progress_ms = (unsigned)GETUPTIMEMS();
    ev_voices++;
    ev_warn_stage = 0;
}

void zinst_note_voice_end(void)
{
    ev_progress_ms = (unsigned)GETUPTIMEMS();
    ev_warn_stage = 0;
}

void zinst_scene(int stage, int act, int character, int demo, int ev_active, unsigned frames)
{
    unsigned now = (unsigned)GETUPTIMEMS();

    if (stage >= 0 && (stage != sc_stage || act != sc_act)) {
        sc_stage = stage;
        sc_act = act;
        zlogd("tjogo", "estagio (stage<<8|act)", (stage << 8) | (act & 0xff));
    }
    if (character >= 0 && character != sc_char) {
        sc_char = character;
        zlogd("tjogo", "personagem", character);
    }
    if (demo != sc_demo) {
        sc_demo = demo;
        zlogd("tjogo", "demo attract", demo);
    }
    if (ev_active && !ev_running) {
        ev_running = 1;
        ev_since_ms = now;
        ev_since_frame = frames;
        ev_progress_ms = now;
        ev_voices = 0;
        ev_warn_stage = 0;
        zlogd("tjogo", "entrou no evento (ev id)", ev_last_ovl);
    } else if (!ev_active && ev_running) {
        ev_running = 0;
        zlogd("tjogo", "saiu do evento: ms", (int)(now - ev_since_ms));
        zlogd("tjogo", "saiu do evento: quadros", (int)(frames - ev_since_frame));
        zlogd("tjogo", "saiu do evento: vozes", (int)ev_voices);
    } else if (ev_running) {
        unsigned idle = now - ev_progress_ms;

        if (idle >= 30000u && ev_warn_stage == 0) {
            ev_warn_stage = 1;
            zlogd("tjogo", "ALERTA: evento sem avanco de fala >=30s (ev id)", ev_last_ovl);
            zlogd("tjogo", "ALERTA: evento ms decorridos", (int)(now - ev_since_ms));
        } else if (idle >= 60000u && ev_warn_stage == 1) {
            ev_warn_stage = 2;
            zlogd("tjogo", "ALERTA: possivel softlock em evento >=60s (ev id)", ev_last_ovl);
        }
    }
}

/* --- tovl: carga de overlays (.ovl) e sincronia de cache ARM11 ----------------------- */

static unsigned ovl_n, ovl_code_n, ovl_bytes, ovl_ms, ovl_err;

void zinst_ovl_add(unsigned raw_bytes, unsigned ms, int has_code, int err)
{
    if (err) {
        ovl_err++;
        return;
    }
    ovl_n++;
    ovl_code_n += has_code != 0;
    ovl_bytes += raw_bytes;
    ovl_ms += ms;
}

void zinst_ovl_report(void)
{
    static unsigned pn, pcn, pms, perr, psync;
    unsigned syncs = zcache_sync_count();

    if (ovl_n != pn || ovl_code_n != pcn || ovl_err != perr || syncs != psync) {
        zlogd("tovl", "overlays carregados (total)", (int)ovl_n);
        zlogd("tovl", "overlays com codigo ARM (total)", (int)ovl_code_n);
        zlogd("tovl", "KB relocados (total)", (int)(ovl_bytes >> 10));
        zlogd("tovl", "ms carregando (total)", (int)ovl_ms);
        zlogd("tovl", "ms na janela", (int)(ovl_ms - pms));
        if (syncs != 0) {
            zlogd("tovl", "sincronias IMemCache1 D+I (total)", (int)syncs);
        }
        if (ovl_err != 0) {
            zlogd("tovl", "ALERTA: erros de overlay (total)", (int)ovl_err);
        }
        pn = ovl_n;
        pcn = ovl_code_n;
        pms = ovl_ms;
        perr = ovl_err;
        psync = syncs;
    }
}

/* --- ttex: texturas vivas, formatos e custo de subir -------------------------------- */

#define TEX_SLOTS 2048

static unsigned int tex_px[TEX_SLOTS];
static int tx_live, tx_peak_kb;
static unsigned tx_live_px;                 /* soma dos texels (incluindo mips) das vivas */
static unsigned tx_up, tx_up_ms_total, tx_fail, tx_free, tx_part, tx_reload;
static unsigned tx_fmt[8], tx_dfmt[16];
static int tx_fail_last;

static unsigned tex_total_px(unsigned type, int w, int h)
{
    unsigned dfmt = (type >> 8) & 0xffu;
    unsigned px = (unsigned)w * (unsigned)h;

    if ((dfmt == 0x02u || dfmt == 0x04u || dfmt == 0x11u || dfmt == 0x12u) &&
        w == h && w > 1 && (w & (w - 1)) == 0) {
        int mw = w >> 1;
        while (mw >= 1) {
            px += (unsigned)mw * (unsigned)mw;
            mw >>= 1;
        }
    }
    return px;
}

/* uma textura subiu (ok) ou falhou; type = formato | modo << 8; ms = tempo de decodificar e subir */
void zinst_tex_upload(int ok, unsigned type, int w, int h, int index, unsigned ms, int reload)
{
    tx_up_ms_total += ms;
    tx_reload += reload != 0;
    if (!ok) {
        tx_fail++;
        tx_fail_last = (int)type;
        return;
    }
    tx_up++;
    tx_fmt[type & 7u]++;
    tx_dfmt[(type >> 8) & 15u]++;
    if (index >= 0 && index < TEX_SLOTS) {
        unsigned px = tex_total_px(type, w, h);

        if (tex_px[index] != 0) { /* o índice foi reaproveitado sem passar por zinst_tex_free */
            tx_live_px -= tex_px[index];
            tx_live--;
        }
        tex_px[index] = px;
        tx_live_px += px;
        tx_live++;
        if ((int)(tx_live_px >> 8) > tx_peak_kb) {
            tx_peak_kb = (int)(tx_live_px >> 8); /* KB de RGBA8888: px * 4 / 1024 */
        }
    }
}

void zinst_tex_free(int index)
{
    tx_free++;
    if (index >= 0 && index < TEX_SLOTS && tex_px[index] != 0) {
        tx_live_px -= tex_px[index];
        tx_live--;
        tex_px[index] = 0;
    }
}

void zinst_tex_part(void)
{
    tx_part++;
}

void zinst_tex_report(void)
{
    static int prev[14];
    static unsigned ms_prev;
    int now[14], i;
    static const char *const names[14] = {
        "uploads (total)", "falhas de decodificacao (total)", "ultimo tipo sem decodificador",
        "liberadas (total)", "vivas", "vivas: RGBA8888 nominal (KB)", "pico vivas: RGBA8888 (KB)",
        "equivalente 16 bpp (KB)", "equivalente ATITC 8 bpp (KB)", "equivalente ATITC 4 bpp (KB)",
        "pedacos kmLoadTexturePart (total)", "recargas sem liberar (total)",
        "ms subindo (janela)", "ms subindo (total)"};
    unsigned px = tx_live_px;

    now[0] = (int)tx_up;
    now[1] = (int)tx_fail;
    now[2] = tx_fail_last;
    now[3] = (int)tx_free;
    now[4] = tx_live;
    now[5] = (int)(px >> 8);
    now[6] = tx_peak_kb;
    now[7] = (int)(px >> 9);
    now[8] = (int)(px >> 10);
    now[9] = (int)(px >> 11);
    now[10] = (int)tx_part;
    now[11] = (int)tx_reload;
    now[12] = (int)(tx_up_ms_total - ms_prev);
    now[13] = (int)tx_up_ms_total;
    ms_prev = tx_up_ms_total;
    for (i = 0; i < 14; i++) {
        if (now[i] != prev[i]) {
            zlogd("ttex", names[i], now[i]);
        }
        prev[i] = now[i];
    }
    /* formatos: quantos uploads de cada um, só quando mudam (poucas vezes por fase) */
    {
        static unsigned pf[8], pd[16];
        static const char *const fmt_names[8] = {
            "formato ARGB1555 (uploads)", "formato RGB565 (uploads)", "formato ARGB4444 (uploads)",
            "formato YUV422 (uploads)", "formato BUMP (uploads)", "formato PAL4 (uploads)",
            "formato PAL8 (uploads)", "formato 7 (uploads)"};
        static const char *const dfmt_names[16] = {
            "modo 0 (uploads)", "modo TWIDDLED (uploads)", "modo TWIDDLED+MIPMAP (uploads)",
            "modo VQ (uploads)", "modo VQ+MIPMAP (uploads)", "modo PAL4 (uploads)",
            "modo PAL4+MIPMAP (uploads)", "modo PAL8 (uploads)", "modo PAL8+MIPMAP (uploads)",
            "modo RECTANGLE (uploads)", "modo 10 (uploads)", "modo STRIDE (uploads)",
            "modo 12 (uploads)", "modo TWIDDLED RECT (uploads)", "modo 14 (uploads)",
            "modo 15 (uploads)"};

        for (i = 0; i < 8; i++) {
            if (tx_fmt[i] != pf[i]) {
                zlogd("ttex", fmt_names[i], (int)tx_fmt[i]);
                pf[i] = tx_fmt[i];
            }
        }
        for (i = 0; i < 16; i++) {
            if (tx_dfmt[i] != pd[i]) {
                zlogd("ttex", dfmt_names[i], (int)tx_dfmt[i]);
                pd[i] = tx_dfmt[i];
            }
        }
    }
}
