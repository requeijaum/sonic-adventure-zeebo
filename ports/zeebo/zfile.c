/* zfile.c — leitura de arquivos pelo BREW IFileMgr (substitui o GDFS do
 * Dreamcast). Os assets do jogo vivem no armazenamento do app, não no .mod. */

#include <AEEStdLib.h>
#include <AEEShell.h>
#include <AEEClassIDs.h>
#include <AEEFile.h>
#include <AEECMemCache1.h>
#include <AEEIMemCache1.h>

#include "zstrip.h"
#include "ztexpack.h"

void zhost_call(void (*fn)(void *), void *arg);
void zlogd(const char *what, const char *name, int value);

static IFileMgr *fm;
static IShell *file_shell;
static IMemCache1 *mem_cache;
static int mc_tried;
static int mc_logged;
static unsigned mc_syncs;

/* --- Containers VFS ZPAK v1 (alinhados a 2048 B para eNAND/EFS2) ------------
 * Cabecalho: 'ZPAK' (0x4b41505a LE), uint32 count, seguido de count entradas
 * ordenadas lexicograficamente de 40 B: { char name[32]; uint32 off; uint32 sz; }.
 * Mantem apenas 1 IFile* aberto por .pak e resolve buscas em O(log N) na RAM. */
#define ZPAK_MAX_ARCHIVES 11
#define ZPAK_MAX_HANDLES  16

struct zpak_entry {
    char name[32];
    uint32 offset;
    uint32 size;
};

struct zpak_arc {
    IFile *f;
    struct zpak_entry *entries;
    int count;
    int kind; /* ZPAK_KIND_*: quando o pak vale (pacote de texturas / voz) */
    int src;  /* 0 = armazenamento do app, 1 = cartão SD (diagnóstico) */
    uint32 cur_off;
};

struct zpak_h {
    int used;
    int arc;
    uint32 base;
    uint32 size;
    uint32 pos;
};

static struct zpak_arc zpaks[ZPAK_MAX_ARCHIVES];
static int zpak_count;
static struct zpak_h zpak_handles[ZPAK_MAX_HANDLES];

static const char *const zpak_names[ZPAK_MAX_ARCHIVES] = {
    "sa1_tex_ptbr.pak", "sa1_tex_en.pak", "sa1_sfx_en.pak",
    "sa1_ovl.pak", "sa1_prs.pak", "sa1_tex.pak", "sa1_bin.pak",
    "sa1_sfx.pak", "sa1_bgm.pak", "sa1_video.pak", "sa1_voice.pak"
};

/* --- Parte fria no cartão SD (pacote dividido) ------------------------------
 * O pacote unificado guarda tudo em fs:/mod/<id>/ (nomes relativos). No
 * pacote dividido o .mod fica instalado no console (~23 MiB em mif/mod) e os
 * assets vão para fs:/card0/games/sa1/ no cartão SD frontal. Toda leitura de
 * asset tenta primeiro o armazenamento do app; se não achar, tenta o cartão.
 * Escrita e configuração (udata/, *.cfg) nunca saem do armazenamento do app.
 * No console o acesso a fs:/card0/ só é concedido com a dependência
 * AEECLSID_CARD0_ACCESS (0x0101414E) no .mif (tools/gen_mif.py). */
#define ZCARD_DIR "fs:/card0/games/sa1/"
#define ZCARD_FULL 96

/* diretório de assets no cartão/pendrive: descobre o slot no boot (card0..7) */
static char zcard_dir[28] = ZCARD_DIR;
static int zcard_logged;

static int zstr_eq(const char *a, const char *b)
{
    while (*a != 0 && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

/* 1 para nomes de asset que podem estar no cartão; 0 para saves, configuração
 * e caminhos já absolutos. */
static int zcard_asset(const char *path)
{
    if (path == 0 || path[0] == 0) {
        return 0;
    }
    if (path[0] == 'f' && path[1] == 's' && path[2] == ':') {
        return 0;
    }
    if (path[0] == 'u' && path[1] == 'd' && path[2] == 'a' && path[3] == 't' &&
        path[4] == 'a' && (path[5] == '/' || path[5] == 0)) {
        return 0;
    }
    if (zstr_eq(path, "prof.cfg") || zstr_eq(path, "gfx.cfg") ||
        zstr_eq(path, "drawdist.cfg") || zstr_eq(path, "dynres.cfg")) {
        return 0;
    }
    return 1;
}

/* ZCARD_DIR + path em out; 0 se não coube */
static int zcard_path(const char *path, char *out, int cap)
{
    int i, n = 0;

    if (path == 0 || out == 0 || cap < 2) {
        return 0;
    }
    for (i = 0; zcard_dir[i] != 0; i++) {
        if (n >= cap - 1) {
            return 0;
        }
        out[n++] = zcard_dir[i];
    }
    for (i = 0; path[i] != 0; i++) {
        if (n >= cap - 1) {
            return 0;
        }
        out[n++] = path[i];
    }
    out[n] = 0;
    return 1;
}

/* 1 se o asset existe no cartão; copia o caminho completo em full */
static int zcard_exists(const char *path, char *full, int cap)
{
    FileInfo info;

    return fm != 0 && zcard_asset(path) && zcard_path(path, full, cap) &&
           IFILEMGR_GetInfo(fm, full, &info) == SUCCESS;
}

static void zcard_note(void)
{
    if (!zcard_logged) {
        zcard_logged = 1;
        zlogd("zcard", zcard_dir, 1);
    }
}

/* monta "fs:/cardN/games/sa1/" em zcard_dir (N = 0..7) */
static void zcard_set_slot(int n)
{
    const char *pre = ZCARD_DIR;
    int i;

    for (i = 0; pre[i] != 0 && i < (int)sizeof zcard_dir - 1; i++) {
        zcard_dir[i] = pre[i];
    }
    zcard_dir[8] = (char)('0' + (n & 7));
    zcard_dir[i] = 0;
}

/* Descobre em qual fs:/cardN está o pacote dividido (SD frontal, USB host ou
 * outro slot). Devolve o N (0..7) ou -1; sem nada, fica o card0 padrão. */
static int zcard_pick(void)
{
    static const char *const probe_file = "fs:/card0/games/sa1/sa1_ovl.pak";
    static const char *const probe_dir = "fs:/card0/games/sa1/";
    FileInfo info;
    char p[48];
    int n;

    if (fm == 0) {
        return -1;
    }
    for (n = 0; n < 8; n++) {
        int i;

        for (i = 0; probe_file[i] != 0; i++) {
            p[i] = probe_file[i];
        }
        p[8] = (char)('0' + n);
        p[i] = 0;
        info.dwSize = 0;
        if (IFILEMGR_GetInfo(fm, p, &info) == SUCCESS) {
            zcard_set_slot(n);
            return n;
        }
    }
    for (n = 0; n < 8; n++) {
        int i;

        for (i = 0; probe_dir[i] != 0; i++) {
            p[i] = probe_dir[i];
        }
        p[8] = (char)('0' + n);
        p[i] = 0;
        info.dwSize = 0;
        if (IFILEMGR_GetInfo(fm, p, &info) == SUCCESS) {
            zcard_set_slot(n);
            return n;
        }
    }
    return -1;
}

/* --- Diagnóstico do teste no console físico --------------------------------
 * Grava um log de eventos e medições em fs:/card0/sa1_diag.log (raiz do cartão
 * SD; é só puxar o cartão e copiar o arquivo num PC). Se o firmware negar a
 * escrita no cartão, cai para udata/sa1_diag.log. As mesmas linhas (até um
 * teto de ZDIAG_DBG_LINES, para não inundar o serial) vão por DBGPRINTF.
 * Formato: "<ms> <tag> <nome> a=<n> b=<n> c=<n> d=<n>" (campos por tag em
 * docs/split-sd-e-mif-card0.md). */
#define ZDIAG_CARD_LOG "fs:/card0/sa1_diag.log"
#define ZDIAG_UDATA_LOG "udata/sa1_diag.log"
#define ZDIAG_BUF 2048
#define ZDIAG_DBG_LINES 500
#define ZDIAG_MISS_LINES 20
#define ZDIAG_LOOSE_MAX 8
#define ZDIAG_CHUNK (32 * 1024)
#define ZDIAG_TARGET (1024 * 1024)

static char zd_buf[ZDIAG_BUF];
static int zd_len;
static int zd_dest; /* 0 nenhum, 1 cartão, 2 udata */
static int zd_opened;
static int zd_slot = -1; /* fs:/cardN escolhido (-1 = nenhum achado) */
static char zd_logpath[40] = ZDIAG_CARD_LOG;
static int zd_card_err;
static int zd_udata_err;
static int zd_dbg_left = ZDIAG_DBG_LINES;
static int zd_miss_lines;
static unsigned zd_last_sum;
static struct {
    void *h;
    int src;
} zd_loose[ZDIAG_LOOSE_MAX];
static struct {
    unsigned open_local, open_card, miss;
    unsigned rd_local, rd_card, bytes_local, bytes_card, ms_local, ms_card;
    unsigned pak_local, pak_card;
    unsigned pkr_local, pkr_card, pkb_local, pkb_card, pkm_local, pkm_card;
    unsigned max_local, max_card;
    unsigned mp3_file, mp3_buf, mp3_card, mp3_local, mp3_err, mp3_done;
    unsigned flush_count, flush_bytes, flush_ms, last_flush_ms, last_flush_bytes, max_flush_ms;
} zds;

static char *zd_pstr(char *d, char *e, const char *s)
{
    while (*s != 0 && d < e) {
        *d++ = *s++;
    }
    return d;
}

static char *zd_pdec(char *d, char *e, int v)
{
    char tmp[12];
    int n = 0;
    unsigned u = v < 0 ? 0u - (unsigned)v : (unsigned)v;

    if (v < 0 && d < e) {
        *d++ = '-';
    }
    do {
        tmp[n++] = (char)('0' + u % 10u);
        u /= 10u;
    } while (u != 0 && n < 11);
    while (n > 0 && d < e) {
        *d++ = tmp[--n];
    }
    return d;
}

static int zd_write_path(const char *path)
{
    IFile *f;
    int n;

    f = IFILEMGR_OpenFile(fm, path, _OFM_APPEND);
    if (f == 0) {
        f = IFILEMGR_OpenFile(fm, path, _OFM_CREATE);
    }
    if (f == 0) {
        return 0;
    }
    (void)IFILE_Seek(f, _SEEK_END, 0);
    n = IFILE_Write(f, zd_buf, (uint32)zd_len);
    IFILE_Release(f);
    return n == zd_len;
}

static void zd_flush(void)
{
    int ok;
    int nbytes = zd_len;
    unsigned t0, dt;

    if (zd_len <= 0 || zd_dest == 0 || fm == 0) {
        zd_len = 0;
        return;
    }
    t0 = (unsigned)GETUPTIMEMS();
    if (zd_dest == 1) {
        ok = zd_write_path(zd_logpath);
        if (!ok) {
            zd_dest = 2;
            ok = zd_write_path(ZDIAG_UDATA_LOG);
        }
    } else {
        ok = zd_write_path(ZDIAG_UDATA_LOG);
    }
    dt = (unsigned)GETUPTIMEMS() - t0;
    if (!ok) {
        zd_dest = 0;
    }
    /* custo da escrita bloqueante no FAT (diagnostico de engasgo) */
    zds.flush_count++;
    zds.flush_bytes += (unsigned)nbytes;
    zds.flush_ms += dt;
    zds.last_flush_ms = dt;
    zds.last_flush_bytes = (unsigned)nbytes;
    if (dt > zds.max_flush_ms) {
        zds.max_flush_ms = dt;
    }
    zd_len = 0;
}

static void zd_commit(const char *line, int n)
{
    char dbg[240];
    int i;

    if (n <= 0) {
        return;
    }
    if (zd_len + n + 2 > ZDIAG_BUF) {
        zd_flush();
    }
    if (n + 1 <= ZDIAG_BUF - zd_len) {
        for (i = 0; i < n; i++) {
            zd_buf[zd_len + i] = line[i];
        }
        zd_buf[zd_len + n] = '\n';
        zd_len += n + 1;
    }
    if (zd_dbg_left > 0) {
        zd_dbg_left--;
        if (n > (int)sizeof dbg - 1) {
            n = (int)sizeof dbg - 1;
        }
        for (i = 0; i < n; i++) {
            dbg[i] = line[i];
        }
        dbg[n] = 0;
        DBGPRINTF("%s", dbg);
    }
#ifdef ZDIAG_EVFLUSH
    /* Build de investigacao: descarrega no volume a cada linha, para o log
     * terminar na ultima sonda ANTES do travamento (o buffer de 2 KiB e o
     * flush a cada 5 s perdem tudo o que ficou em RAM). */
    zd_flush();
#endif
}

void zdiag_ev(const char *tag, const char *name, int a, int b, int c, int d)
{
    char line[240];
    char *p = line;
    char *e = line + sizeof line - 1;

    if (!zd_opened) {
        return;
    }
    p = zd_pdec(p, e, (int)(GETUPTIMEMS() & 0x7fffffffu));
    p = zd_pstr(p, e, " ");
    p = zd_pstr(p, e, tag != 0 ? tag : "?");
    p = zd_pstr(p, e, " ");
    p = zd_pstr(p, e, name != 0 ? name : "?");
    p = zd_pstr(p, e, " a=");
    p = zd_pdec(p, e, a);
    p = zd_pstr(p, e, " b=");
    p = zd_pdec(p, e, b);
    p = zd_pstr(p, e, " c=");
    p = zd_pdec(p, e, c);
    p = zd_pstr(p, e, " d=");
    p = zd_pdec(p, e, d);
    zd_commit(line, (int)(p - line));
}

static void zd_raw(const char *text)
{
    char line[200];
    char *p = line;
    char *e = line + sizeof line - 1;

    p = zd_pdec(p, e, (int)(GETUPTIMEMS() & 0x7fffffffu));
    p = zd_pstr(p, e, " ");
    p = zd_pstr(p, e, text);
    zd_commit(line, (int)(p - line));
}

static void zd_note_miss(const char *path, int r, int err)
{
    zds.miss++;
    if (zd_miss_lines < ZDIAG_MISS_LINES && path != 0) {
        zd_miss_lines++;
        zdiag_ev("miss", path, r, err, 0, 0);
    }
}

static void zd_note_loose(int src, int bytes, unsigned ms)
{
    if (bytes <= 0) {
        return;
    }
    if (src == 1) {
        zds.rd_card++;
        zds.bytes_card += (unsigned)bytes;
        zds.ms_card += ms;
        if ((int)ms > (int)zds.max_card) {
            zds.max_card = ms;
        }
    } else {
        zds.rd_local++;
        zds.bytes_local += (unsigned)bytes;
        zds.ms_local += ms;
        if ((int)ms > (int)zds.max_local) {
            zds.max_local = ms;
        }
    }
}

static void zd_loose_add(void *h, int src)
{
    int i;

    for (i = 0; i < ZDIAG_LOOSE_MAX; i++) {
        if (zd_loose[i].h == 0) {
            zd_loose[i].h = h;
            zd_loose[i].src = src;
            return;
        }
    }
}

static void zd_loose_del(void *h)
{
    int i;

    for (i = 0; i < ZDIAG_LOOSE_MAX; i++) {
        if (zd_loose[i].h == h) {
            zd_loose[i].h = 0;
            return;
        }
    }
}

static int zd_loose_src(void *h)
{
    int i;

    for (i = 0; i < ZDIAG_LOOSE_MAX; i++) {
        if (zd_loose[i].h == h) {
            return zd_loose[i].src;
        }
    }
    return 0;
}

static void zd_speed(const char *path, int src)
{
    IFile *f;
    unsigned char *buf;
    unsigned t0, t1;
    int got = 0, n;

    buf = (unsigned char *)MALLOC((uint32)ZDIAG_CHUNK);
    if (buf == 0) {
        zdiag_ev("spderr", path, src, -1, 0, 0);
        return;
    }
    t0 = (unsigned)GETUPTIMEMS();
    f = IFILEMGR_OpenFile(fm, path, _OFM_READ);
    if (f == 0) {
        int err = IFILEMGR_GetLastError(fm);

        FREE(buf);
        zdiag_ev("spderr", path, src, err, 0, 0);
        return;
    }
    while (got < ZDIAG_TARGET) {
        int want = ZDIAG_TARGET - got < ZDIAG_CHUNK ? ZDIAG_TARGET - got : ZDIAG_CHUNK;

        n = IFILE_Read(f, (char *)buf, (uint32)want);
        if (n <= 0) {
            break;
        }
        got += n;
    }
    IFILE_Release(f);
    t1 = (unsigned)GETUPTIMEMS();
    FREE(buf);
    {
        unsigned ms = t1 - t0;
        int kbps = ms > 0 ? (int)(((unsigned)got >> 10) * 1000u / ms) : 0;

        zdiag_ev("spd", path, src, got, (int)ms, kbps);
    }
}

void zdiag_init(void)
{
    IFile *f;
    int i;

    if (zd_opened) {
        return;
    }
    zd_opened = 1;
    zd_len = 0;
    zd_dest = 0;
    zd_card_err = 0;
    zd_udata_err = 0;
    zd_dbg_left = ZDIAG_DBG_LINES;
    zd_miss_lines = 0;
    zd_last_sum = 0;
    for (i = 0; i < (int)sizeof zds; i++) {
        ((char *)&zds)[i] = 0;
    }
    for (i = 0; i < ZDIAG_LOOSE_MAX; i++) {
        zd_loose[i].h = 0;
        zd_loose[i].src = 0;
    }
    if (fm == 0) {
        return;
    }
    /* escolhe o slot fs:/cardN com o pacote (o pendrive USB pode cair em
     * card0..card7; sem SD frontal o primeiro hotplug costuma ser o card0) */
    zd_slot = zcard_pick();
    if (zd_slot >= 0) {
        const char *pre = ZDIAG_CARD_LOG;
        int k;

        for (k = 0; pre[k] != 0; k++) {
            zd_logpath[k] = pre[k];
        }
        zd_logpath[8] = (char)('0' + zd_slot);
        zd_logpath[k] = 0;
    } else {
        zd_slot = -1;
        zd_logpath[0] = 0;
        for (i = 0; ZDIAG_CARD_LOG[i] != 0; i++) {
            zd_logpath[i] = ZDIAG_CARD_LOG[i];
        }
        zd_logpath[i] = 0;
    }
    /* log na raiz do cartão/pendrive; sem permissão, cai para udata/ */
    f = IFILEMGR_OpenFile(fm, zd_logpath, _OFM_APPEND);
    if (f == 0) {
        f = IFILEMGR_OpenFile(fm, zd_logpath, _OFM_CREATE);
    }
    if (f != 0) {
        (void)IFILE_Seek(f, _SEEK_END, 0);
        IFILE_Release(f);
        zd_dest = 1;
    } else {
        zd_card_err = IFILEMGR_GetLastError(fm);
        f = IFILEMGR_OpenFile(fm, ZDIAG_UDATA_LOG, _OFM_APPEND);
        if (f == 0) {
            f = IFILEMGR_OpenFile(fm, ZDIAG_UDATA_LOG, _OFM_CREATE);
        }
        if (f != 0) {
            (void)IFILE_Seek(f, _SEEK_END, 0);
            IFILE_Release(f);
            zd_dest = 2;
        } else {
            zd_udata_err = IFILEMGR_GetLastError(fm);
        }
    }
    zd_raw("# ===== boot sa1z diag " __DATE__ " " __TIME__ " =====");
    zdiag_ev("boot", "logdest 1=card 2=udata", zd_dest, zd_card_err, zd_udata_err, 0);
    zdiag_ev("probe", "cardslot 0..7 ou -1", zd_slot, 0, 0, 0);
    zdiag_ev("probe", zcard_dir, zd_slot, 0, 0, 0);
    zdiag_ev("probe", zd_logpath, zd_dest, 0, 0, 0);
    {
        uint32 tot = 0, fre = 0;
        char root[16] = "fs:/card0/";
        int r;

        if (zd_slot >= 0) {
            root[8] = (char)('0' + zd_slot);
        }
        r = IFILEMGR_GetFreeSpaceEx(fm, root, &tot, &fre);
        zdiag_ev("boot", "free card slot MB tot/free", r, (int)(tot >> 20), (int)(fre >> 20), 0);
    }
    {
        uint32 tot = 0;
        uint32 fre = IFILEMGR_GetFreeSpace(fm, &tot);

        zdiag_ev("boot", "free local MB tot/free", 0, (int)(tot >> 20), (int)((fre == 0xffffffffu ? 0u : fre) >> 20), 0);
    }
    zd_flush();
}

void zdiag_probe(void)
{
    static const char *const root_tpl = "fs:/card0/";
    static const char *const file_tpl = "fs:/card0/games/sa1/sa1_ovl.pak";
    static const char *const tmp_tpl = "fs:/card0/sa1_probe.tmp";
    FileInfo info;
    char root[16], wp[40];
    IFile *f;
    int r, n;

    if (!zd_opened || fm == 0) {
        return;
    }
    /* todos os slots fs:/card0..card7: raiz, espaco livre e nosso sa1_ovl.pak */
    for (n = 0; n < 8; n++) {
        char label[32];
        char fp[48];
        int i;

        for (i = 0; root_tpl[i] != 0; i++) {
            root[i] = root_tpl[i];
        }
        root[8] = (char)('0' + n);
        root[i] = 0;

        /* "fs:/cardN/" */
        label[0] = 0;
        {
            static const char *const l0 = "getinfo ";
            int k;

            for (k = 0; l0[k] != 0; k++) {
                label[k] = l0[k];
            }
            for (i = 0; root[i] != 0; i++) {
                label[k + i] = root[i];
            }
            label[k + i] = 0;
        }
        info.dwSize = 0;
        r = IFILEMGR_GetInfo(fm, root, &info);
        zdiag_ev("probe", label, r, r == SUCCESS ? (int)info.dwSize : IFILEMGR_GetLastError(fm), 0, 0);
        if (r == SUCCESS) {
            uint32 tot = 0, fre = 0;
            int fr = IFILEMGR_GetFreeSpaceEx(fm, root, &tot, &fre);

            {
                static const char *const l1 = "free MB tot/free ";
                int k;
                char lb[40];

                for (k = 0; l1[k] != 0; k++) {
                    lb[k] = l1[k];
                }
                lb[k] = (char)('0' + n);
                lb[k + 1] = 0;
                zdiag_ev("probe", lb, fr, (int)(tot >> 20), (int)(fre >> 20), 0);
            }
        }
        for (i = 0; file_tpl[i] != 0; i++) {
            fp[i] = file_tpl[i];
        }
        fp[8] = (char)('0' + n);
        fp[i] = 0;
        info.dwSize = 0;
        r = IFILEMGR_GetInfo(fm, fp, &info);
        if (r == SUCCESS || n <= 3) {
            char fl[48];

            fl[0] = 0;
            {
                static const char *const l2 = "sa1_ovl.pak at cardN ";
                int k;

                for (k = 0; l2[k] != 0; k++) {
                    fl[k] = l2[k];
                }
                fl[k] = (char)('0' + n);
                fl[k + 1] = 0;
            }
            zdiag_ev("probe", fl, r, r == SUCCESS ? (int)info.dwSize : IFILEMGR_GetLastError(fm), 0, 0);
        }
    }

    /* listagem de diretorios de fs:/ (nomes de volumes/slots reconhecidos) */
    r = IFILEMGR_EnumInit(fm, "fs:/", TRUE);
    if (r == SUCCESS) {
        int cnt = 0;
        FileInfo fi2;

        while (cnt < 24) {
            if (!IFILEMGR_EnumNext(fm, &fi2)) {
                break;
            }
            fi2.szName[sizeof(fi2.szName) - 1] = 0;
            zdiag_ev("enumdir", fi2.szName, (int)(unsigned char)fi2.attrib, (int)fi2.dwSize, 0, 0);
            cnt++;
        }
        zdiag_ev("enumdir", "count", cnt, 0, 0, 0);
    } else {
        zdiag_ev("enumdir", "EnumInit fs:/ err", r, IFILEMGR_GetLastError(fm), 0, 0);
    }

    /* caminhos do slot escolhido */
    {
        char p[96];

        if (zcard_path("event_adx.zva", p, (int)sizeof p)) {
            info.dwSize = 0;
            r = IFILEMGR_GetInfo(fm, p, &info);
            zdiag_ev("probe", "getinfo card event_adx.zva", r, r == SUCCESS ? (int)info.dwSize : IFILEMGR_GetLastError(fm), 0, 0);
        }
    }
    info.dwSize = 0;
    r = IFILEMGR_GetInfo(fm, "sa1g.mod", &info);
    zdiag_ev("probe", "getinfo local sa1g.mod", r, r == SUCCESS ? (int)info.dwSize : IFILEMGR_GetLastError(fm), 0, 0);

    /* sonda de escrita no slot escolhido (cria, grava, confere, remove) */
    {
        int i;

        for (i = 0; tmp_tpl[i] != 0; i++) {
            wp[i] = tmp_tpl[i];
        }
        wp[8] = (char)('0' + (zd_slot >= 0 ? zd_slot : 0));
        wp[i] = 0;
    }
    (void)IFILEMGR_Remove(fm, wp);
    f = IFILEMGR_OpenFile(fm, wp, _OFM_CREATE);
    if (f != 0) {
        int wr = IFILE_Write(f, "sa1probe", 8);
        int gr, rm;

        IFILE_Release(f);
        info.dwSize = 0;
        gr = IFILEMGR_GetInfo(fm, wp, &info);
        rm = IFILEMGR_Remove(fm, wp);
        zdiag_ev("probe", "write card probe", wr, gr, rm, (int)info.dwSize);
    } else {
        zdiag_ev("probe", "write card probe", -1, IFILEMGR_GetLastError(fm), 0, 0);
    }

    /* velocidade de leitura: 1 MiB do slot escolhido e 1 MiB do .mod local */
    {
        char sp[96];

        if (zcard_path("sa1_prs.pak", sp, (int)sizeof sp)) {
            zd_speed(sp, 1);
        }
    }
    info.dwSize = 0;
    if (IFILEMGR_GetInfo(fm, "sa1g.mod", &info) == SUCCESS) {
        zd_speed("sa1g.mod", 0);
    } else if (IFILEMGR_GetInfo(fm, "sa1n.mod", &info) == SUCCESS) {
        zd_speed("sa1n.mod", 0);
    } else if (IFILEMGR_GetInfo(fm, "sa1z.mod", &info) == SUCCESS) {
        zd_speed("sa1z.mod", 0);
    } else {
        zdiag_ev("spderr", "local .mod", 0, IFILEMGR_GetLastError(fm), 0, 0);
    }
    zd_flush();
}

void zdiag_tick(unsigned now_ms)
{
    uint32 total = 0, maior = 0, livre;

    if (!zd_opened) {
        return;
    }
    if (zd_last_sum == 0) {
        zd_last_sum = now_ms != 0 ? now_ms : 1u;
        return;
    }
    if (now_ms - zd_last_sum < 5000u) {
        return;
    }
    zd_last_sum = now_ms;
    livre = GETRAMFREE(&total, &maior);
    zdiag_ev("sum", "mem KB livre/tot/maior", (int)(livre >> 10), (int)(total >> 10), (int)(maior >> 10), 0);
    zdiag_ev("sum", "open loc/card/miss", (int)zds.open_local, (int)zds.open_card, (int)zds.miss, 0);
    zdiag_ev("sum", "paks loc/card", (int)zds.pak_local, (int)zds.pak_card, 0, 0);
    zdiag_ev("sum", "pak L rd/KB/ms", (int)zds.pkr_local, (int)(zds.pkb_local >> 10), (int)zds.pkm_local, 0);
    zdiag_ev("sum", "pak C rd/KB/ms", (int)zds.pkr_card, (int)(zds.pkb_card >> 10), (int)zds.pkm_card, 0);
    zdiag_ev("sum", "lo L rd/KB/ms", (int)zds.rd_local, (int)(zds.bytes_local >> 10), (int)zds.ms_local, 0);
    zdiag_ev("sum", "lo C rd/KB/ms", (int)zds.rd_card, (int)(zds.bytes_card >> 10), (int)zds.ms_card, 0);
    zdiag_ev("sum", "max rd ms L/C", (int)zds.max_local, (int)zds.max_card, 0, 0);
    zdiag_ev("sum", "mp3 file/buf/card/loc", (int)zds.mp3_file, (int)zds.mp3_buf, (int)zds.mp3_card, (int)zds.mp3_local);
    zdiag_ev("sum", "mp3 err/done", (int)zds.mp3_err, (int)zds.mp3_done, 0, 0);
    zdiag_ev("sum", "flush last ms/bytes/count/max", (int)zds.last_flush_ms, (int)zds.last_flush_bytes,
             (int)zds.flush_count, (int)zds.max_flush_ms);
    zdiag_ev("sum", "flush total ms/bytes", (int)zds.flush_ms, (int)zds.flush_bytes, 0, 0);
    zd_flush();
}

void zdiag_close(void)
{
    if (!zd_opened) {
        return;
    }
    zdiag_ev("boot", "close logdest", zd_dest, 0, 0, 0);
    zdiag_ev("boot", "flush total ms/count/max/bytes", (int)zds.flush_ms, (int)zds.flush_count,
             (int)zds.max_flush_ms, (int)zds.flush_bytes);
    zd_flush();
    zd_opened = 0;
    zd_dest = 0;
    zd_len = 0;
}

void zdiag_mp3(const char *kind, const char *name, const char *path, int mode, int code, int ms)
{
    char line[240];
    char *p = line;
    char *e = line + sizeof line - 1;
    int card = (path != 0 && path[0] == 'f' && path[1] == 's' && path[2] == ':');

    if (!zd_opened) {
        return;
    }
    if (mode == 0) {
        zds.mp3_file++;
        if (card) {
            zds.mp3_card++;
        } else {
            zds.mp3_local++;
        }
    } else {
        zds.mp3_buf++;
    }
    if (code != 0) {
        zds.mp3_err++;
    }
    p = zd_pdec(p, e, (int)(GETUPTIMEMS() & 0x7fffffffu));
    p = zd_pstr(p, e, " mp3 ");
    p = zd_pstr(p, e, kind != 0 ? kind : "?");
    p = zd_pstr(p, e, " name=");
    p = zd_pstr(p, e, name != 0 ? name : "?");
    p = zd_pstr(p, e, " mode=");
    p = zd_pstr(p, e, mode == 0 ? "file" : "buf");
    p = zd_pstr(p, e, " src=");
    p = zd_pstr(p, e, card ? "card" : "local");
    p = zd_pstr(p, e, " code=");
    p = zd_pdec(p, e, code);
    p = zd_pstr(p, e, " ms=");
    p = zd_pdec(p, e, ms);
    if (path != 0 && path[0] != 0) {
        p = zd_pstr(p, e, " path=");
        p = zd_pstr(p, e, path);
    }
    zd_commit(line, (int)(p - line));
    if (code != 0) {
        zd_flush();
    }
}

void zdiag_mp3_done(const char *name, const char *path, int mode, int ms)
{
    char line[240];
    char *p = line;
    char *e = line + sizeof line - 1;
    int card = (path != 0 && path[0] == 'f' && path[1] == 's' && path[2] == ':');

    if (!zd_opened) {
        return;
    }
    zds.mp3_done++;
    p = zd_pdec(p, e, (int)(GETUPTIMEMS() & 0x7fffffffu));
    p = zd_pstr(p, e, " mp3done name=");
    p = zd_pstr(p, e, name != 0 ? name : "?");
    p = zd_pstr(p, e, " mode=");
    p = zd_pstr(p, e, mode == 0 ? "file" : "buf");
    p = zd_pstr(p, e, " src=");
    p = zd_pstr(p, e, card ? "card" : "local");
    p = zd_pstr(p, e, " ms=");
    p = zd_pdec(p, e, ms);
    zd_commit(line, (int)(p - line));
}

void zdiag_mp3_err(const char *kind, const char *name, int cmd, int status)
{
    char line[240];
    char *p = line;
    char *e = line + sizeof line - 1;

    if (!zd_opened) {
        return;
    }
    zds.mp3_err++;
    p = zd_pdec(p, e, (int)(GETUPTIMEMS() & 0x7fffffffu));
    p = zd_pstr(p, e, " mp3err ");
    p = zd_pstr(p, e, kind != 0 ? kind : "?");
    p = zd_pstr(p, e, " name=");
    p = zd_pstr(p, e, name != 0 ? name : "?");
    p = zd_pstr(p, e, " cmd=");
    p = zd_pdec(p, e, cmd);
    p = zd_pstr(p, e, " st=");
    p = zd_pdec(p, e, status);
    zd_commit(line, (int)(p - line));
    zd_flush();
}

/* Abre um asset com src/saída de tamanho: src 0 = armazenamento do app,
 * 1 = cartão SD. Registra aberturas e falhas no diagnóstico. */
static IFile *zfile_open_read_asset_src(const char *path, int *src_out, int *size_out)
{
    /* cópia estática: o nome pode estar na pilha da corrotina do jogo */
    static char name[128];
    IFile *f;
    char full[ZCARD_FULL];
    FileInfo info;
    int i;

    if (src_out != 0) {
        *src_out = -1;
    }
    if (size_out != 0) {
        *size_out = 0;
    }
    if (fm == 0 || path == 0) {
        return 0;
    }
    for (i = 0; path[i] != 0 && i < (int)sizeof name - 1; i++) {
        name[i] = path[i];
    }
    name[i] = 0;
    if ((f = IFILEMGR_OpenFile(fm, name, _OFM_READ)) != 0) {
        if (src_out != 0) {
            *src_out = 0;
        }
        zds.open_local++;
        if (size_out != 0 && IFILEMGR_GetInfo(fm, name, &info) == SUCCESS) {
            *size_out = (int)info.dwSize;
        }
        return f;
    }
    if (!zcard_asset(path) || !zcard_path(path, full, (int)sizeof full)) {
        return 0;
    }
    info.dwSize = 0;
    {
        int gr = IFILEMGR_GetInfo(fm, full, &info);

        if (gr != SUCCESS) {
            zd_note_miss(path, gr, IFILEMGR_GetLastError(fm));
            return 0;
        }
    }
    for (i = 0; full[i] != 0 && i < (int)sizeof name - 1; i++) {
        name[i] = full[i];
    }
    name[i] = 0;
    if ((f = IFILEMGR_OpenFile(fm, name, _OFM_READ)) != 0) {
        if (src_out != 0) {
            *src_out = 1;
        }
        zds.open_card++;
        zcard_note();
        if (size_out != 0) {
            *size_out = (int)info.dwSize;
        }
        return f;
    }
    zd_note_miss(path, 0, IFILEMGR_GetLastError(fm));
    return 0;
}

static uint32 zpak_u32(const unsigned char *p)
{
    return (uint32)p[0] | ((uint32)p[1] << 8) | ((uint32)p[2] << 16) | ((uint32)p[3] << 24);
}

static int zpak_strcmp(const char *a, const char *b)
{
    while (*a != 0 && *a == *b) {
        a++;
        b++;
    }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

/* Normaliza nome de asset (minusculas, sem sufixo ";N"); devolve 0 para pastas/VMU */
static int zpak_norm(const char *path, char *out)
{
    int i = 0;

    if (path == 0 || path[0] == 0) {
        return 0;
    }
    for (i = 0; path[i] != 0 && path[i] != ';'; i++) {
        char c = path[i];

        if (c == '/' || c == '\\' || i >= 31) {
            return 0;
        }
        out[i] = (char)(c >= 'A' && c <= 'Z' ? c + 32 : c);
    }
    out[i] = 0;
    if ((out[0] == 's' && out[1] == 'a' && out[2] == '1' && out[3] == 'v' && out[4] == 'm' && out[5] == 'u') ||
        (out[0] == 'v' && out[1] == 'm' && out[2] == 'u')) {
        return 0;
    }
    return i > 0;
}

static void zpak_mount_all(void)
{
    int i;

    zpak_count = 0;
    if (fm == 0) {
        return;
    }
    for (i = 0; i < ZPAK_MAX_ARCHIVES; i++) {
        unsigned char hd[8];
        uint32 t0 = (uint32)GETUPTIMEMS();
        int src = -1;
        int fsz = 0;
        IFile *f = zfile_open_read_asset_src(zpak_names[i], &src, &fsz);
        uint32 cnt;

        if (f == 0) {
            continue;
        }
        if (IFILE_Read(f, hd, 8) == 8 && zpak_u32(hd) == 0x4b41505au) {
            cnt = zpak_u32(hd + 4);
            if (cnt > 0 && cnt <= 8192u) {
                struct zpak_entry *tab = (struct zpak_entry *)MALLOC(cnt * 40u);

                if (tab != 0) {
                    uint32 k;
                    int ok = 1;

                    for (k = 0; k < cnt; k++) {
                        unsigned char raw[40];
                        int c;

                        if (IFILE_Read(f, raw, 40) != 40) {
                            ok = 0;
                            break;
                        }
                        for (c = 0; c < 32; c++) {
                            tab[k].name[c] = (char)raw[c];
                        }
                        tab[k].name[31] = 0;
                        tab[k].offset = zpak_u32(raw + 32);
                        tab[k].size = zpak_u32(raw + 36);
                    }
                    if (ok) {
                        zpaks[zpak_count].f = f;
                        zpaks[zpak_count].entries = tab;
                        zpaks[zpak_count].count = (int)cnt;
                        zpaks[zpak_count].kind = (i == 0) ? ZPAK_KIND_TEX_PT
                                               : (i == 1) ? ZPAK_KIND_TEX_EN
                                               : (i == 2) ? ZPAK_KIND_VOICE_EN : ZPAK_KIND_NORMAL;
                        zpaks[zpak_count].src = src == 1 ? 1 : 0;
                        zpaks[zpak_count].cur_off = 8u + cnt * 40u;
                        if (src == 1) {
                            zds.pak_card++;
                        } else {
                            zds.pak_local++;
                        }
                        zdiag_ev("pak", zpak_names[i], src == 1 ? 1 : 0, fsz, (int)cnt,
                                 (int)((uint32)GETUPTIMEMS() - t0));
                        zpak_count++;
                        continue;
                    }
                    FREE(tab);
                }
            }
        }
        IFILE_Release(f);
    }
}

static void zpak_unmount_all(void)
{
    int i;

    for (i = 0; i < ZPAK_MAX_HANDLES; i++) {
        zpak_handles[i].used = 0;
    }
    for (i = 0; i < zpak_count; i++) {
        if (zpaks[i].entries != 0) {
            FREE(zpaks[i].entries);
            zpaks[i].entries = 0;
        }
        if (zpaks[i].f != 0) {
            IFILE_Release(zpaks[i].f);
            zpaks[i].f = 0;
        }
        zpaks[i].count = 0;
    }
    zpak_count = 0;
}

static int zpak_find(const char *path, int *out_arc, const struct zpak_entry **out_ent)
{
    char key[32];
    int a;
    int pack = zstrip_tex_pack();
    int voice = zstrip_voice_mode();

    if (zpak_count == 0 || !zpak_norm(path, key)) {
        return 0;
    }
    for (a = 0; a < zpak_count; a++) {
        const struct zpak_entry *tab = zpaks[a].entries;
        int lo = 0, hi = zpaks[a].count - 1;

        if (!ztex_pak_active(zpaks[a].kind, pack, voice)) {
            continue;
        }

        while (lo <= hi) {
            int mid = (lo + hi) >> 1;
            int cmp = zpak_strcmp(key, tab[mid].name);

            if (cmp == 0) {
                *out_arc = a;
                *out_ent = &tab[mid];
                return 1;
            }
            if (cmp < 0) {
                hi = mid - 1;
            } else {
                lo = mid + 1;
            }
        }
    }
    return 0;
}

static int is_zpak_handle(const void *h)
{
    return (const unsigned char *)h >= (const unsigned char *)&zpak_handles[0] &&
           (const unsigned char *)h < (const unsigned char *)&zpak_handles[ZPAK_MAX_HANDLES];
}

static int zpak_read_at(int arc, uint32 abs_off, void *dst, int len)
{
    struct zpak_arc *p = &zpaks[arc];
    int total = 0;
    uint32 t0 = (uint32)GETUPTIMEMS();

    if (p->f == 0 || len <= 0) {
        return 0;
    }
    if (p->cur_off != abs_off) {
        if (IFILE_Seek(p->f, _SEEK_START, (int32)abs_off) != SUCCESS) {
            p->cur_off = 0xffffffffu;
            return -1;
        }
        p->cur_off = abs_off;
    }
    while (total < len) {
        int n = IFILE_Read(p->f, (char *)dst + total, (uint32)(len - total));

        if (n <= 0) {
            break;
        }
        total += n;
        p->cur_off += (uint32)n;
    }
    if (total > 0) {
        uint32 ms = (uint32)GETUPTIMEMS() - t0;

        if (p->src == 1) {
            zds.pkr_card++;
            zds.pkb_card += (unsigned)total;
            zds.pkm_card += ms;
            if (ms > zds.max_card) {
                zds.max_card = ms;
            }
        } else {
            zds.pkr_local++;
            zds.pkb_local += (unsigned)total;
            zds.pkm_local += ms;
            if (ms > zds.max_local) {
                zds.max_local = ms;
            }
        }
    }
    return total;
}

int zfile_open(IShell *shell)
{
    if (fm != 0) {
        return 1;
    }
    if (shell == 0 ||
        ISHELL_CreateInstance(shell, AEECLSID_FILEMGR, (void **)&fm) !=
            AEE_SUCCESS) {
        fm = 0;
        return 0;
    }
    file_shell = shell;
    zdiag_init();
    zpak_mount_all();
    return 1;
}

void zfile_close(void)
{
    zpak_unmount_all();
    zdiag_close();
    if (mem_cache != 0) {
        IMemCache1_Release(mem_cache);
        mem_cache = 0;
    }
    mc_tried = 0;
    file_shell = 0;
    if (fm != 0) {
        IFILEMGR_Release(fm);
        fm = 0;
    }
}

struct cache_op {
    uint32 addr;
    uint32 size;
};

static void cache_sync_host(void *arg)
{
    struct cache_op *op = (struct cache_op *)arg;

    if (!mc_tried) {
        mc_tried = 1;
        if (file_shell == 0 ||
            ISHELL_CreateInstance(file_shell, AEECLSID_CMemCache1,
                                  (void **)&mem_cache) != AEE_SUCCESS) {
            mem_cache = 0;
        }
    }
    if (mem_cache != 0) {
        (void)IMemCache1_ClearCache(mem_cache, op->addr, op->size,
                                    MEMSPACE_CACHE_FLUSH, MEMSPACE_DATACACHE);
        (void)IMemCache1_ClearCache(mem_cache, op->addr, op->size,
                                    MEMSPACE_CACHE_INVALIDATE, MEMSPACE_INSTCACHE);
        mc_syncs++;
    }
}

/* Sincroniza D-cache -> RAM e invalida I-cache no ARM1136J-S (cache Harvard) após
 * descomprimir/relocar código ARM de overlay (.ovlc_*). No zeebx AEECLSID_CMemCache1
 * (0x0106e415) não existe e vira no-op após a primeira sondagem; no aparelho real limpa o range. */
void zcache_sync_code(void *addr, unsigned int size)
{
    struct cache_op op;

    if (addr == 0 || size == 0 || (mc_tried && mem_cache == 0)) {
        return;
    }
    op.addr = (uint32)(unsigned long)addr;
    op.size = (uint32)size;
    zhost_call(cache_sync_host, &op);
    if (!mc_logged && mc_tried) {
        mc_logged = 1;
        zlogd("tovl", "cache IMemCache1 ativo (aparelho)", mem_cache != 0 ? 1 : 0);
    }
}

unsigned zcache_sync_count(void)
{
    return mc_syncs;
}

int zcache_hw_status(void)
{
    return !mc_tried ? -1 : (mem_cache != 0 ? 1 : 0);
}

/* 1 se o arquivo existe solto no IFileMgr (para IMedia ZMM_FILE_NAME direto) */
int zfile_is_loose(const char *path)
{
    FileInfo info;
    char full[ZCARD_FULL];

    if (fm == 0 || path == 0) {
        return 0;
    }
    if (IFILEMGR_GetInfo(fm, path, &info) == SUCCESS) {
        return 1;
    }
    return zcard_exists(path, full, (int)sizeof full);
}

/* Se path é um arquivo solto que o IFileMgr/IMedia pode abrir direto (no app ou
 * no cartão), copia o caminho a passar ao IMedia em out e devolve 1. */
int zfile_loose_path(const char *path, char *out, int cap)
{
    FileInfo info;
    char full[ZCARD_FULL];
    int i;

    if (fm == 0 || path == 0 || out == 0 || cap < 2) {
        return 0;
    }
    if (IFILEMGR_GetInfo(fm, path, &info) == SUCCESS) {
        for (i = 0; path[i] != 0 && i < cap - 1; i++) {
            out[i] = path[i];
        }
        out[i] = 0;
        return 1;
    }
    if (zcard_exists(path, full, (int)sizeof full)) {
        for (i = 0; full[i] != 0 && i < cap - 1; i++) {
            out[i] = full[i];
        }
        out[i] = 0;
        zcard_note();
        return 1;
    }
    return 0;
}

/* tamanho do arquivo, ou -1 */
int zfile_size(const char *path)
{
    FileInfo info;
    char full[ZCARD_FULL];
    int arc;
    const struct zpak_entry *ent;

    if (fm == 0 || path == 0) {
        return -1;
    }
    if (zpak_find(path, &arc, &ent)) {
        return (int)ent->size;
    }
    if (IFILEMGR_GetInfo(fm, path, &info) == SUCCESS) {
        return (int)info.dwSize;
    }
    if (!zcard_asset(path) || !zcard_path(path, full, (int)sizeof full)) {
        return -1;
    }
    info.dwSize = 0;
    {
        int gr = IFILEMGR_GetInfo(fm, full, &info);

        if (gr != SUCCESS) {
            zd_note_miss(path, gr, IFILEMGR_GetLastError(fm));
            return -1;
        }
    }
    return (int)info.dwSize;
}

/* lê o arquivo inteiro em dst (até cap bytes); devolve os bytes lidos ou -1 */
int zfile_read(const char *path, void *dst, int cap)
{
    IFile *f;
    int total = 0;
    int src = 0;
    int arc;
    const struct zpak_entry *ent;

    if (fm == 0 || path == 0 || dst == 0 || cap < 0) {
        return -1;
    }
    if (zpak_find(path, &arc, &ent)) {
        int want = (int)ent->size < cap ? (int)ent->size : cap;

        return want > 0 ? zpak_read_at(arc, ent->offset, dst, want) : 0;
    }
    if ((f = zfile_open_read_asset_src(path, &src, 0)) == 0) {
        return -1;
    }
    {
        uint32 t0 = (uint32)GETUPTIMEMS();

        while (total < cap) {
            int n = IFILE_Read(f, (char *)dst + total, (uint32)(cap - total));

            if (n <= 0) {
                break;
            }
            total += n;
        }
        zd_note_loose(src, total, (uint32)GETUPTIMEMS() - t0);
    }
    IFILE_Release(f);
    return total;
}

/* grava (cria/substitui) path; usado para instalar o pacote de assets */
int zfile_write(const char *path, const void *src, int len)
{
    IFile *f;
    int n;

    if (fm == 0) {
        return -1;
    }
    (void)IFILEMGR_Remove(fm, path);
    f = IFILEMGR_OpenFile(fm, path, _OFM_CREATE);
    if (f == 0) {
        return -1;
    }
    n = IFILE_Write(f, (const char *)src, (uint32)len);
    IFILE_Release(f);
    return n;
}

int zfile_append(const char *path, const void *src, int len)
{
    IFile *f;
    int n;

    if (fm == 0 || path == 0 || src == 0 || len <= 0) {
        return -1;
    }
    f = IFILEMGR_OpenFile(fm, path, _OFM_APPEND);
    if (f == 0) {
        f = IFILEMGR_OpenFile(fm, path, _OFM_CREATE);
    }
    if (f == 0) {
        return -1;
    }
    (void)IFILE_Seek(f, _SEEK_END, 0);
    n = IFILE_Write(f, (const char *)src, (uint32)len);
    IFILE_Release(f);
    return n;
}

int zfile_mkdir(const char *path)
{
    int r;

    if (fm == 0 || path == 0) {
        return -1;
    }
    r = IFILEMGR_MkDir(fm, path);
    return (r == SUCCESS || r == EFILEEXISTS) ? 0 : -1;
}

int zfile_remove(const char *path)
{
    if (fm == 0 || path == 0) {
        return -1;
    }
    return IFILEMGR_Remove(fm, path) == SUCCESS ? 0 : -1;
}

/* --- handles (para o shim de GDFS) --- */

void *zfile_handle_open(const char *path)
{
    int i, arc;
    const struct zpak_entry *ent;

    if (fm == 0 || path == 0) {
        return 0;
    }
    if (zpak_find(path, &arc, &ent)) {
        for (i = 0; i < ZPAK_MAX_HANDLES; i++) {
            if (!zpak_handles[i].used) {
                zpak_handles[i].used = 1;
                zpak_handles[i].arc = arc;
                zpak_handles[i].base = ent->offset;
                zpak_handles[i].size = ent->size;
                zpak_handles[i].pos = 0;
                return &zpak_handles[i];
            }
        }
    }
    {
        int src = 0;
        IFile *f = zfile_open_read_asset_src(path, &src, 0);

        if (f != 0) {
            zd_loose_add(f, src == 1 ? 1 : 0);
        }
        return (void *)f;
    }
}

void zfile_handle_close(void *h)
{
    if (h != 0) {
        if (is_zpak_handle(h)) {
            ((struct zpak_h *)h)->used = 0;
            return;
        }
        zd_loose_del(h);
        IFILE_Release((IFile *)h);
    }
}

int zfile_handle_read(void *h, void *dst, int len)
{
    if (is_zpak_handle(h)) {
        struct zpak_h *zh = (struct zpak_h *)h;
        int rem = (int)(zh->size - zh->pos);
        int want = len < rem ? len : rem;
        int got;

        if (want <= 0) {
            return 0;
        }
        got = zpak_read_at(zh->arc, zh->base + zh->pos, dst, want);
        if (got > 0) {
            zh->pos += (uint32)got;
        }
        return got;
    }
    {
        uint32 t0 = (uint32)GETUPTIMEMS();
        int n = IFILE_Read((IFile *)h, (char *)dst, (uint32)len);

        zd_note_loose(zd_loose_src(h), n, (uint32)GETUPTIMEMS() - t0);
        return n;
    }
}

/* posiciona em offset bytes desde o início; 0 se ok */
int zfile_handle_seek(void *h, int offset)
{
    if (is_zpak_handle(h)) {
        struct zpak_h *zh = (struct zpak_h *)h;

        if (offset < 0 || (uint32)offset > zh->size) {
            return -1;
        }
        zh->pos = (uint32)offset;
        return 0;
    }
    return IFILE_Seek((IFile *)h, _SEEK_START, offset) == SUCCESS ? 0 : -1;
}

/* relogio em ms para medir leituras (zgdfs.c) */
unsigned int zgdfs_now(void)
{
    return (unsigned int)GETUPTIMEMS();
}
