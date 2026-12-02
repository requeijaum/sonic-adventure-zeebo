/* zgdfs.c — subconjunto do GDFS do Shinobi sobre o BREW IFileMgr.
 *
 * O jogo lê assets do GD-ROM por gdFsOpen -> gdFsGetFileSize -> gdFsRead
 * (setores de 2048 bytes) -> gdFsClose (src/system/loader.c). Aqui o mesmo
 * contrato lê arquivos do armazenamento do app. A leitura é síncrona e
 * completa na chamada, então stat/wait nunca ficam pendentes.
 *
 * Nomes: o disco ignora caixa e traz ";1" em alguns; tenta o nome exato,
 * depois sem sufixo ";N", depois em minúsculas (o pacote é gerado assim).
 * Não implementados (devolvem erro): diretórios, gdFsOpenRange, DMA/Trans32,
 * TOC. */

#include <kamui.h>
#include <shinobi.h>

#include "zstrip.h"
#include "zrebase.h"
#include "assets/prs.h"

#define SECTOR 2048
#define NHANDLE 8
#define NAMEMAX 64

struct GDS_FS_HANDLE {
    void *file; /* IFile; 0 = livre */
    Sint32 size;
    Sint32 pos; /* próximo setor */
    Sint32 stat;
    Sint32 err;
};

static struct GDS_FS_HANDLE handles[NHANDLE];

/* arquivo virtual: o MOVIE.BIN que falta na pasta do jogo. O jogo o le por cima de movie_entry
 * (funcao em ROM, a leitura e ignorada), entao so o tamanho em setores importa; sem isso o
 * gdFsOpen falhava e o jogo parava em "TRAP OPEN" antes da abertura (zeebx-qt, 24/11) */
#define ZVIRT ((void *)1)
#define MOVIE_BIN_SIZE 185976 /* o do disco (0x2d678) */
static Sint32 global_err;

static int try_open(const char *name, struct GDS_FS_HANDLE *h)
{
    h->file = zfile_handle_open(name);
    if (h->file == 0) {
        return 0;
    }
    h->size = zfile_size(name);
    if (h->size < 0) {
        zfile_handle_close(h->file);
        h->file = 0;
        return 0;
    }
    return 1;
}

void zlog(const char *what, const char *name, int value);
unsigned zinst_ms(void);

/* os programas de campo, stage, chefe, jardim e evento: o .mod ainda não os
 * tem (game.mk PROGRAMS só linka advertise e summary). Abrir um deles hoje
 * leva a um salto para dados do SH-4; em vez disso, o jogo recomeça. */
/* nomes dos programas sem código no .mod (game.mk gera zprogs.c a partir de
 * config/, sem os de PROGRAMS); fraco: o applet sozinho não tem a lista */
extern const char *const zmissing_programs[] __attribute__((weak));

/* 0 quando iguais, como strcmp (sem libc no applet) */
static int zstreq(const char *a, const char *b)
{
    while (*a != 0 && *a == *b) {
        a++;
        b++;
    }
    return *a != *b;
}

static int missing_program(const char *name)
{
    char low[24];
    int i;
    int dot = -1;

    if (zmissing_programs == 0) {
        return 0;
    }
    for (i = 0; i < 23 && name[i] != 0; i++) {
        low[i] = (char)(name[i] >= 'A' && name[i] <= 'Z' ? name[i] + 32 : name[i]);
        if (low[i] == '.') {
            dot = i;
        }
    }
    low[i] = 0;
    /* só o binário do programa: <nome>.prs ou <nome>.bin */
    if (dot <= 0 || !(zstreq(low + dot, ".prs") == 0 || zstreq(low + dot, ".bin") == 0)) {
        return 0;
    }
    low[dot] = 0;
    for (i = 0; zmissing_programs[i] != 0; i++) {
        if (zstreq(low, zmissing_programs[i]) == 0) {
            return 1;
        }
    }
    return 0;
}


/* overlays de dados dos programas (game.mk OVL_PROGRAMS, tools/gen_ovl.py): o
 * .data de cada programa mora em <P>.ovl (PRS) e e carregado na regiao unica
 * zovl_region quando o jogo abre <P>.prs/<P>.bin. Formato em gen_ovl.py. */
extern unsigned char zovl_region[] __attribute__((weak));
extern unsigned char zovl_end[] __attribute__((weak));
extern const unsigned int zovl_build_stamp __attribute__((weak));
void *malloc(unsigned int n);
void free(void *p);
void *memcpy(void *d, const void *s, unsigned long n);

struct zovl_hdr {
    unsigned int magic, ro_ref, rw_ref, rw_start, nrel, rel_raw, rel_prs, dat_raw, dat_prs;
};

static unsigned int zovl_rd(const unsigned char *p)
{
    return (unsigned int)p[0] | (unsigned int)p[1] << 8 | (unsigned int)p[2] << 16 |
           (unsigned int)p[3] << 24;
}

/* 1 se o zovl_load acabou de carregar o overlay do programa aberto */
static int zovl_ok;
/* o prs_decompress (assets/prs.c) pula a proxima descompressao: o binario SH-4 do programa, que o
 * jogo le em MODULE_AREA/EVENT_MODULE, nao e executado nem lido (dados e codigo vem do overlay ARM) */
int zprs_skip_next;
unsigned zprs_skipped;

/* o codigo do programa: regiao propria (zovlc_<grupo>), mesmo esquema do dado. O cabecalho
 * 'OVL2' traz, depois das 11 palavras: contagem de relocs, bytes crus, bytes em PRS, bytes do
 * codigo, bytes em PRS, endereco de link e tamanho da regiao. at = onde as duas partes PRS
 * (relocs, codigo) comecam no arquivo */
static int zovl_load_code(unsigned char *buf, unsigned int at, unsigned int delta_ro,
                          unsigned int delta_rw, unsigned int *code_bytes)
{
    unsigned int c[7], i;
    unsigned char *region, *rel;

    *code_bytes = 0;
    for (i = 0; i < 7; i++) {
        c[i] = zovl_rd(buf + 44 + 4 * i);
    }
    if (c[3] > c[6]) {
        zlog("ovl", "codigo maior que a regiao", (int)c[3]);
        return 0;
    }
    region = (unsigned char *)(unsigned long)(c[5] + delta_rw);
    rel = (unsigned char *)malloc(c[1] + 4);
    if (rel == 0 || prs_unpack(buf + at, (int)c[2], rel, (int)c[1]) < 0 ||
        prs_unpack(buf + at + c[2], (int)c[4], region, (int)c[3]) < 0) {
        zlog("ovl", "PRS do codigo invalido", (int)c[3]);
        free(rel);
        return 0;
    }
    for (i = 0; i < c[0]; i++) {
        unsigned int e = zovl_rd(rel + 4 * i);
        unsigned char *p = region + (e & 0x3fffffffu);
        unsigned int v;

        if ((e >> 30) & 1u) {
            /* bl/b para o .mod (RO): o RO e o RW sobem por quantidades diferentes, o campo
             * relativo de 24 bits (em palavras) soma a diferenca */
            int imm = (int)(zovl_rd(p) << 8) >> 8;

            imm += (int)(delta_ro - delta_rw) / 4;
            v = (zovl_rd(p) & 0xff000000u) | ((unsigned int)imm & 0x00ffffffu);
        } else {
            v = zovl_rd(p) + ((e >> 31) != 0 ? delta_rw : delta_ro);
        }

        p[0] = (unsigned char)v;
        p[1] = (unsigned char)(v >> 8);
        p[2] = (unsigned char)(v >> 16);
        p[3] = (unsigned char)(v >> 24);
    }
    zcache_sync_code(region, c[3]);
    zlog("ovl", "codigo", (int)c[3]);
    *code_bytes = c[3];
    free(rel);
    return 1;
}

static int parse_ev_id(const char *low)
{
    int v = 0, i;

    if (low[0] != 'e' || low[1] != 'v' || low[6] != 0) {
        return -1;
    }
    for (i = 2; i < 6; i++) {
        char c = low[i];
        int d = (c >= '0' && c <= '9') ? (c - '0')
              : (c >= 'a' && c <= 'f') ? (c - 'a' + 10) : -1;

        if (d < 0) {
            return -1;
        }
        v = (v << 4) | d;
    }
    return v;
}

static void zovl_load(const char *low)
{
    char name[40];
    unsigned char *buf, *rel;
    unsigned int h[11], i, delta_ro, delta_rw, hdr, code_bytes = 0;
    unsigned int t0;
    unsigned char *region;
    int n, size, ev_id;

    if (zovl_region == 0) {
        return;
    }
    for (n = 0; low[n] != 0 && n < 30; n++) {
        name[n] = low[n];
    }
    name[n++] = '.'; name[n++] = 'o'; name[n++] = 'v'; name[n++] = 'l'; name[n] = 0;
    size = zfile_size(name);
    if (size < 44) {
        return; /* programa sem overlay (advertise, summary, ...) */
    }
    t0 = zinst_ms();
    buf = (unsigned char *)malloc((unsigned int)size);
    if (buf == 0 || zfile_read(name, buf, size) != size) {
        zlog("ovl", "falha ao ler", size);
        zinst_ovl_add(0, 0, 0, 1);
        free(buf);
        return;
    }
    for (i = 0; i < 11; i++) {
        h[i] = zovl_rd(buf + 4 * i);
    }
    /* 'OVL3'/'OVL1': so dados; 'OVL4'/'OVL2': dados + codigo (7 palavras extras em 44..71).
     * 'OVL3' (48 B) e 'OVL4' (76 B) trazem nos 4 bytes finais do cabecalho o carimbo de 32 bits
     * zovl_build_stamp do link de sa1g.elf, bloqueando relocacao cruzada entre builds diferentes. */
    if (h[0] == 0x334c564fu || h[0] == 0x344c564fu) {
        unsigned int has_code = (h[0] == 0x344c564fu);
        unsigned int got_stamp;

        hdr = has_code ? 76u : 48u;
        if ((unsigned int)size < hdr) {
            zlog("ovl", "cabecalho truncado", size);
            zinst_ovl_add(0, 0, 0, 1);
            free(buf);
            return;
        }
        got_stamp = zovl_rd(buf + hdr - 4u);
        {
            const unsigned int *stamp_p = &zovl_build_stamp;

            if (stamp_p != 0 && *stamp_p != 0u && got_stamp != *stamp_p) {
                zlog("ovl", "ERRO build_stamp divergente (ovl)", (int)got_stamp);
                zlog("ovl", "ERRO build_stamp esperado (mod)", (int)*stamp_p);
                zlog("ovl", name, -1);
                zinst_ovl_add(0, 0, (int)has_code, 1);
                free(buf);
                return;
            }
        }
    } else if (h[0] == 0x314c564fu || h[0] == 0x324c564fu) {
        hdr = h[0] == 0x324c564fu ? 72u : 44u;
    } else {
        zlog("ovl", "magia invalida", (int)h[0]);
        zinst_ovl_add(0, 0, 0, 1);
        free(buf);
        return;
    }
    /* a regiao do grupo deste programa (modulo, field, extra ou tikal) */
    delta_rw = (unsigned int)(unsigned long)zovl_region - h[2];
    region = (unsigned char *)(unsigned long)(h[9] + delta_rw);
    if (h[7] > h[10]) {
        zlog("ovl", "maior que a regiao", (int)h[7]);
        zinst_ovl_add(0, 0, 0, 1);
        free(buf);
        return;
    }
    rel = (unsigned char *)malloc(h[5] + 4);
    if (rel == 0 || prs_unpack(buf + hdr, (int)h[6], rel, (int)h[5]) < 0 ||
        prs_unpack(buf + hdr + h[6], (int)h[8], region, (int)h[7]) < 0) {
        zlog("ovl", "PRS invalido", size);
        zinst_ovl_add(0, 0, 0, 1);
        free(rel);
        free(buf);
        return;
    }
    /* reloca: a diferenca entre o endereco real e o de link de cada classe */
    delta_ro = (unsigned int)(unsigned long)&gdFsOpen - h[1];
    for (i = 0; i < h[4]; i++) {
        unsigned int e = zovl_rd(rel + 4 * i);
        unsigned char *p = region + (e & 0x7fffffffu);
        unsigned int v = zovl_rd(p) + ((e >> 31) != 0 ? delta_rw : delta_ro);

        p[0] = (unsigned char)v;
        p[1] = (unsigned char)(v >> 8);
        p[2] = (unsigned char)(v >> 16);
        p[3] = (unsigned char)(v >> 24);
    }
    zlog("ovl", name, (int)h[7]);
    ev_id = parse_ev_id(low);
    if (ev_id >= 0) {
        zinst_note_event_ovl(ev_id);
    }
    zovl_ok = 1;
    free(rel);
    if (hdr == 72u || hdr == 76u) {
        if (!zovl_load_code(buf, hdr + h[6] + h[8], delta_ro, delta_rw, &code_bytes)) {
            zinst_ovl_add(0, 0, 1, 1);
            free(buf);
            return;
        }
        zprof_ovl_set_code((const void *)(unsigned long)(zovl_rd(buf + 64) + delta_rw),
                           code_bytes, low);
    }
    {
        unsigned int dt_ovl = zinst_ms() - t0;

        zinst_ovl_add(h[7] + code_bytes, dt_ovl, hdr == 72u, 0);
        if (__builtin_expect(zprof_mode != 0, 0)) {
            zp_acc.cpu_io_ms += dt_ovl;
        }
    }
    free(buf);
}

/* zdups.c (gerado): programa linkado aberto -> seus dados duplicados */
void zprog_enter(const char *low) __attribute__((weak));

/* o último nome aberto: o som do jogo lê um MLT e o entrega logo ao sdMultiUnitDownload */
static char last_name[28];

const char *zgdfs_last_name(void) { return last_name; }

GDFS gdFsOpen(const char *fname, GDFS_DIRREC gf_dirrec)
{
    if (fname != 0) {
        int q;

        for (q = 0; q < 27 && fname[q] != 0; q++) {
            last_name[q] = fname[q];
        }
        last_name[q] = 0;
    }
    if (fname != 0 && (zprog_enter != 0 || zovl_region != 0)) {
        char low[24];
        int k, dot = -1;

        for (k = 0; k < 23 && fname[k] != 0; k++) {
            low[k] = (char)(fname[k] >= 'A' && fname[k] <= 'Z' ? fname[k] + 32 : fname[k]);
            if (low[k] == '.') {
                dot = k;
            }
        }
        low[k] = 0;
        if (dot > 0 && (zstreq(low + dot, ".prs") == 0 || zstreq(low + dot, ".bin") == 0)) {
            zprs_skip_next = 0;
            zovl_ok = 0;
            low[dot] = 0;
            zovl_load(low);
            /* advertise e summary nao tem overlay (ARM linkado no .mod), mas o SH-4 deles em
             * MODULE_AREA tambem nao e lido: o jogo so poe a tabela de entrada por cima */
            if ((zovl_ok || zstreq(low, "advertise") == 0 || zstreq(low, "summary") == 0) && dot > 0 &&
                fname[dot] != 0 && (fname[dot + 1] == 'P' || fname[dot + 1] == 'p')) {
                zprs_skip_next = 1;
            }
            if (zprog_enter != 0) {
                zprog_enter(low);
            }
        }
    }
    if (fname != 0 && missing_program(fname)) {
        void zgame_reset(void) __attribute__((weak));

        zlog("gdFs", "programa ausente, reset", 0);
        zlog("gdFs", fname, 0);
        if (zgame_reset != 0) {
            zgame_reset();
        }
    }
    char buf[NAMEMAX];
    int n = 0;
    int i;
    struct GDS_FS_HANDLE *h = 0;

    (void)gf_dirrec;
    for (i = 0; i < NHANDLE && h == 0; i++) {
        if (handles[i].file == 0) {
            h = &handles[i];
        }
    }
    if (h == 0) {
        global_err = GDD_ERR_NOHNDL;
        return 0;
    }
    if (fname == 0) {
        global_err = GDD_ERR_NOTFOUND;
        return 0;
    }
    /* copia sem o sufixo ";N" */
    while (fname[n] != 0 && fname[n] != ';' && n < NAMEMAX - 1) {
        buf[n] = fname[n];
        n++;
    }
    buf[n] = 0;
    if (!try_open(buf, h)) {
        for (i = 0; i < n; i++) {
            if (buf[i] >= 'A' && buf[i] <= 'Z') {
                buf[i] = (char)(buf[i] + 32);
            }
        }
        if (!try_open(buf, h)) {
            int blen = n;
            int is_mlt = (blen > 4 && zstreq(buf + blen - 4, ".mlt") == 0);
            char zsf_probe[NAMEMAX];

            if (is_mlt) {
                for (i = 0; i < blen - 4; i++) {
                    zsf_probe[i] = buf[i];
                }
                zsf_probe[blen - 4] = '.';
                zsf_probe[blen - 3] = 'z';
                zsf_probe[blen - 2] = 's';
                zsf_probe[blen - 1] = 'f';
                zsf_probe[blen] = 0;
            }
            if (zstreq(buf, "movie.bin") == 0 || zstreq(buf, "loader.bin") == 0) {
                h->file = ZVIRT;
                h->size = MOVIE_BIN_SIZE;
                zlog("gdFsOpen", "BIN ausente: arquivo virtual", h->size);
            } else if (zprs_skip_next) {
                /* <prog>.prs SH-4 ausente no pacote enxuto: o overlay ARM .ovl ja foi carregado */
                h->file = ZVIRT;
                h->size = SECTOR;
                zlog("gdFsOpen", "PRS SH-4 virtual (overlay ARM ativo)", h->size);
            } else if (is_mlt && zfile_size(zsf_probe) > 0) {
                /* .mlt bruto removido em O1: sdMultiUnitDownload le o .zsf correspondente */
                h->file = ZVIRT;
                h->size = SECTOR;
                zlog("gdFsOpen", "MLT virtual (.zsf presente)", h->size);
            } else if (zstreq(buf, "event_adx.afs") == 0 && zfile_size("event_adx.zva") > 0) {
                /* event_adx.afs removido em O1: vozes servidas por event_adx.zva */
                h->file = ZVIRT;
                h->size = SECTOR;
                zlog("gdFsOpen", "AFS virtual (.zva presente)", h->size);
            } else {
                zlog("gdFsOpen MISS", fname, 0);
                global_err = GDD_ERR_NOTFOUND;
                return 0;
            }
        }
    }
    zlog("gdFsOpen ok", fname, h->size);
    h->pos = 0;
    h->stat = GDD_STAT_IDLE;
    h->err = GDD_ERR_OK;
    global_err = GDD_ERR_OK;
    return h;
}

Bool gdFsGetFileSize(GDFS gdfs, Sint32 *fsize)
{
    if (gdfs == 0 || gdfs->file == 0 || fsize == 0) {
        return FALSE;
    }
    *fsize = gdfs->size;
    return TRUE;
}

Sint32 gdFsSeek(GDFS gdfs, Sint32 sctno, Sint32 type)
{
    Sint32 total;

    if (gdfs == 0 || gdfs->file == 0) {
        return GDD_ERR_ILLHNDL;
    }
    total = (gdfs->size + SECTOR - 1) / SECTOR;
    if (type == GDD_SEEK_CUR) {
        sctno += gdfs->pos;
    } else if (type == GDD_SEEK_END) {
        sctno = total - sctno;
    }
    if (sctno < 0 || sctno > total ||
        (gdfs->file != ZVIRT && zfile_handle_seek(gdfs->file, sctno * SECTOR) != 0)) {
        return GDD_ERR_ILLREQ;
    }
    gdfs->pos = sctno;
    return GDD_ERR_OK;
}

Sint32 gdFsTell(GDFS gdfs)
{
    return (gdfs != 0 && gdfs->file != 0) ? gdfs->pos : GDD_ERR_ILLHNDL;
}

Sint32 gdFsCheckEof(GDFS gdfs, Bool *iseof)
{
    if (gdfs == 0 || gdfs->file == 0 || iseof == 0) {
        return GDD_ERR_ILLHNDL;
    }
    *iseof = (gdfs->pos * SECTOR >= gdfs->size) ? TRUE : FALSE;
    return GDD_ERR_OK;
}

/* o jogo lê MOVIE.BIN por cima de movie_entry e outros programas por cima de
 * loader_entry: aqui são funções em ROM, então a leitura anda o arquivo e não
 * grava (até haver carga de programas) */
extern int movie_entry(int list) __attribute__((weak));
extern void loader_entry(void) __attribute__((weak));
extern unsigned char loader_buffer[] __attribute__((weak));

/* arquivos com ponteiros do DC lidos para dentro da arena (hoje só as falas
 * do campo, field_messages em zrebase.c): cada palavra alinhada que aponta
 * para a arena (0x0c900000..0x0cffffff, ou 0x8c...) vira o endereço ARM */
extern unsigned char field_messages[] __attribute__((weak));
#define FIELD_MESSAGES_MAX 0x8000
static void zgdfs_relocate(void *buf, int bytes)
{
    unsigned long *w = (unsigned long *)buf;
    int n = bytes / 4;
    int i;
    int moved = 0;

    if (field_messages == 0 || (unsigned char *)buf < field_messages ||
        (unsigned char *)buf >= field_messages + FIELD_MESSAGES_MAX ||
        ((unsigned long)buf & 3u) != 0) {
        return;
    }
    for (i = 0; i < n; i++) {
        unsigned long a = w[i] & 0x1fffffffu;

        if ((w[i] >> 29) != 0 && (w[i] >> 29) != 4) {
            continue; /* só P0/P1 (0x0c... e 0x8c...) */
        }
        if (a >= 0x0c900000u && a < 0x0d000000u) {
            w[i] = ZDC(a);
            moved++;
        }
    }
    zlog("gdFs", "ponteiros do DC relocados", moved);
}

extern unsigned int zgdfs_now(void);
/* lê até nsct setores a partir do próximo; para no fim do arquivo */
Sint32 gdFsRead(GDFS gdfs, Sint32 nsct, void *buf)
{
    Sint32 want;
    Sint32 left;
    int got;

    if (gdfs == 0 || gdfs->file == 0 || buf == 0 || nsct < 0) {
        return GDD_ERR_ILLHNDL;
    }
    left = gdfs->size - gdfs->pos * SECTOR;
    want = nsct * SECTOR;
    if (want > left) {
        want = left;
    }
    if ((movie_entry != 0 && buf == (void *)movie_entry) ||
        (loader_entry != 0 && buf == (void *)loader_entry) ||
        (loader_buffer != 0 && buf == (void *)loader_buffer)) {
        zlog("gdFs", "leitura sobre codigo, ignorada", want);
        got = want;
    } else {
        {
            unsigned int t0 = zgdfs_now();

            if (gdfs->file == ZVIRT) {
                unsigned char *z = (unsigned char *)buf;
                int k;

                for (k = 0; k < want; k++) {
                    z[k] = 0;
                }
                got = want;
            } else {
                got = want > 0 ? zfile_handle_read(gdfs->file, buf, want) : 0;
            }
            t0 = zgdfs_now() - t0;
            if (t0 > 50) {
                zlog("gdFs", "leitura lenta ms", (int)t0);
                zlog("gdFs", "bytes", want);
            }
        }
    }
    zgdfs_relocate(buf, got);
    if (got < want) {
        gdfs->stat = GDD_STAT_ERR;
        gdfs->err = GDD_ERR_FATAL;
        return GDD_ERR_FATAL;
    }
    gdfs->pos += (got + SECTOR - 1) / SECTOR;
    gdfs->stat = GDD_STAT_COMPLETE;
    gdfs->err = GDD_ERR_OK;
    return GDD_ERR_OK;
}

Sint32 gdFsGetStat(GDFS gdfs)
{
    zlog("poll", "gdFsGetStat", (int)__builtin_return_address(0));
    return (gdfs != 0 && gdfs->file != 0) ? gdfs->stat : GDD_STAT_FATAL;
}

Sint32 gdFsGetErrStat(GDFS gdfs)
{
    return (gdfs != 0 && gdfs->file != 0) ? gdfs->err : GDD_ERR_ILLHNDL;
}

Sint32 gdFsStopRd(GDFS gdfs)
{
    if (gdfs != 0 && gdfs->file != 0) {
        gdfs->stat = GDD_STAT_IDLE;
    }
    return GDD_ERR_OK;
}

void gdFsClose(GDFS gdfs)
{
    if (gdfs != 0 && gdfs->file != 0) {
        if (gdfs->file != ZVIRT) {
            zfile_handle_close(gdfs->file);
        }
        gdfs->file = 0;
    }
}

/* como loader_read do jogo: abre, mede, lê em setores, fecha. Devolve o
 * tamanho em bytes ou -1. dst precisa de cap >= tamanho arredondado a setor */
int zgdfs_read_file(const char *name, void *dst, int cap)
{
    Sint32 size;
    Sint32 sectors;
    GDFS f = gdFsOpen(name, 0);

    if (f == 0) {
        return -1;
    }
    if (!gdFsGetFileSize(f, &size) || size > cap) {
        gdFsClose(f);
        return -1;
    }
    sectors = (size + SECTOR - 1) / SECTOR;
    if (gdFsRead(f, sectors, dst) != GDD_ERR_OK) {
        gdFsClose(f);
        return -1;
    }
    gdFsClose(f);
    return size;
}

/* --- ciclo de vida e estado da unidade ----------------------------------
 * Não há unidade: a "mídia" é o armazenamento do app. A unidade fica sempre
 * pronta (nem OPEN nem BUSY), então o loader nunca pede troca de disco. */

Sint32 gdFsInit(Sint32 max_open, void *gdfs_work, Sint32 max_dirent,
                void *dirbuf)
{
    (void)max_open;
    (void)gdfs_work;
    (void)max_dirent;
    (void)dirbuf;
    global_err = GDD_ERR_OK;
    return GDD_ERR_OK;
}

void gdFsFinish(void)
{
    int i;

    for (i = 0; i < NHANDLE; i++) {
        gdFsClose(&handles[i]);
    }
}

void gdFsExecServer(void)
{
}

/* DC: 2 = STANDBY (disco girando, pronto) */
Sint32 gdFsGetDrvStat(void)
{
    return 2;
}

Sint32 gdFsReqDrvStat(void)
{
    return GDD_ERR_OK;
}

void gdFsEntryErrFuncAll(GDFS_ERRFUNC errfunc, void *obj)
{
    (void)errfunc; /* nenhuma leitura falha de forma assíncrona */
    (void)obj;
}

Sint32 gdFsChangeDir(const char *dirname)
{
    (void)dirname; /* pacote plano: só o diretório do app */
    return GDD_ERR_OK;
}

Sint32 gdFsGetDirInfo(const char *name, GDFS_DIRINFO *dirinfo)
{
    GDFS f = gdFsOpen(name, 0);

    if (f == 0) {
        return GDD_ERR_NOTFOUND;
    }
    if (dirinfo != 0) {
        dirinfo->fad = 0; /* sem endereço de setor no armazenamento */
        dirinfo->fsize = f->size;
        dirinfo->flag = 0;
    }
    gdFsClose(f);
    return GDD_ERR_OK;
}

GDFS gdFsOpenRange(Sint32 stsct, Sint32 nsct)
{
    (void)stsct;
    (void)nsct;
    global_err = GDD_ERR_ILLREQ; /* sem endereçamento por setor absoluto */
    return 0;
}

Sint32 gdFsReqRd32(GDFS gdfs, Sint32 nsct, void *buf)
{
    return gdFsRead(gdfs, nsct, buf); /* síncrono, como gdFsRead */
}
