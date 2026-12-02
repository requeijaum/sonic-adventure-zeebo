/* zfile.c — leitura de arquivos pelo BREW IFileMgr (substitui o GDFS do
 * Dreamcast). Os assets do jogo vivem no armazenamento do app, não no .mod. */

#include <AEEStdLib.h>
#include <AEEShell.h>
#include <AEEClassIDs.h>
#include <AEEFile.h>
#include <AEECMemCache1.h>
#include <AEEIMemCache1.h>

#include "zstrip.h"

void zhost_call(void (*fn)(void *), void *arg);
void zlogd(const char *what, const char *name, int value);

static IFileMgr *fm;
static IShell *file_shell;
static IMemCache1 *mem_cache;
static int mc_tried;
static int mc_logged;
static unsigned mc_syncs;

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
    return 1;
}

void zfile_close(void)
{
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

/* tamanho do arquivo, ou -1 */
int zfile_size(const char *path)
{
    FileInfo info;

    if (fm == 0 || IFILEMGR_GetInfo(fm, path, &info) != SUCCESS) {
        return -1;
    }
    return (int)info.dwSize;
}

/* lê o arquivo inteiro em dst (até cap bytes); devolve os bytes lidos ou -1 */
int zfile_read(const char *path, void *dst, int cap)
{
    IFile *f;
    int total = 0;

    if (fm == 0 || (f = IFILEMGR_OpenFile(fm, path, _OFM_READ)) == 0) {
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
    int i;

    for (i = 0; i < (int)sizeof name - 1 && path[i] != 0; i++) {
        name[i] = path[i];
    }
    name[i] = 0;
    return fm != 0 ? (void *)IFILEMGR_OpenFile(fm, name, _OFM_READ) : 0;
}

void zfile_handle_close(void *h)
{
    if (h != 0) {
        IFILE_Release((IFile *)h);
    }
}

int zfile_handle_read(void *h, void *dst, int len)
{
    return IFILE_Read((IFile *)h, (char *)dst, (uint32)len);
}

/* posiciona em offset bytes desde o início; 0 se ok */
int zfile_handle_seek(void *h, int offset)
{
    return IFILE_Seek((IFile *)h, _SEEK_START, offset) == SUCCESS ? 0 : -1;
}

/* relogio em ms para medir leituras (zgdfs.c) */
unsigned int zgdfs_now(void)
{
    return (unsigned int)GETUPTIMEMS();
}
