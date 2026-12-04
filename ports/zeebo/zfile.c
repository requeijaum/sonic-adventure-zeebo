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
        IFile *f = IFILEMGR_OpenFile(fm, zpak_names[i], _OFM_READ);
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
                        zpaks[zpak_count].cur_off = 8u + cnt * 40u;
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
    zpak_mount_all();
    return 1;
}

void zfile_close(void)
{
    zpak_unmount_all();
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

    return (fm != 0 && path != 0 && IFILEMGR_GetInfo(fm, path, &info) == SUCCESS) ? 1 : 0;
}

/* tamanho do arquivo, ou -1 */
int zfile_size(const char *path)
{
    FileInfo info;
    int arc;
    const struct zpak_entry *ent;

    if (fm == 0 || path == 0) {
        return -1;
    }
    if (zpak_find(path, &arc, &ent)) {
        return (int)ent->size;
    }
    if (IFILEMGR_GetInfo(fm, path, &info) != SUCCESS) {
        return -1;
    }
    return (int)info.dwSize;
}

/* lê o arquivo inteiro em dst (até cap bytes); devolve os bytes lidos ou -1 */
int zfile_read(const char *path, void *dst, int cap)
{
    IFile *f;
    int total = 0;
    int arc;
    const struct zpak_entry *ent;

    if (fm == 0 || path == 0 || dst == 0 || cap < 0) {
        return -1;
    }
    if (zpak_find(path, &arc, &ent)) {
        int want = (int)ent->size < cap ? (int)ent->size : cap;

        return want > 0 ? zpak_read_at(arc, ent->offset, dst, want) : 0;
    }
    if ((f = IFILEMGR_OpenFile(fm, path, _OFM_READ)) == 0) {
        return -1;
    }
    while (total < cap) {
        int n = IFILE_Read(f, (char *)dst + total, (uint32)(cap - total));

        if (n <= 0) {
            break;
        }
        total += n;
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
    /* cópia estática: o nome pode estar na pilha da corrotina do jogo */
    static char name[128];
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
    for (i = 0; i < (int)sizeof name - 1 && path[i] != 0; i++) {
        name[i] = path[i];
    }
    name[i] = 0;
    return (void *)IFILEMGR_OpenFile(fm, name, _OFM_READ);
}

void zfile_handle_close(void *h)
{
    if (h != 0) {
        if (is_zpak_handle(h)) {
            ((struct zpak_h *)h)->used = 0;
            return;
        }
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
    return IFILE_Read((IFile *)h, (char *)dst, (uint32)len);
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
