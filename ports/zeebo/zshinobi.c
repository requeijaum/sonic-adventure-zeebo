/* zshinobi.c — o que o jogo pede do Shinobi (sy*) e dados soltos.
 *
 * Os stubs de bu, fm, kb, pd e sd são gerados por tools/gen_stubs.py a partir
 * dos headers (zstubs.c). Aqui ficam o heap, os dados e o que precisa de
 * comportamento: syMalloc/syFree vão para o heap do BREW, o cache é no-op. */

#include <AEEStdLib.h>
#include <string.h>
void *memmove(void *d, const void *s, unsigned int n);
int strncmp(const char *a, const char *b, unsigned int n);
char *strncpy(char *d, const char *s, unsigned int n);

void *syMalloc(unsigned int size)
{
    return MALLOC(size);
}

void syFree(void *p)
{
    if (p != 0) {
        FREE(p);
    }
}

/* o monte do Shinobi é o do BREW */
void syMallocInit(void *heap, unsigned int size)
{
    (void)heap;
    (void)size;
}

void syMallocFinish(void)
{
}

/* cache do SH-4: ARM11 com cache coerente para o que o jogo faz */
void syCacheICI_P2_(void)
{
}

/* globais do Shinobi lidos por sbinit/interrupções */
int sygIntMode;
unsigned char sygIntStack[4096];
volatile int syIntNestCount;

/* driver de som: handle da DMA do G2 e área de trabalho do driver */
void *sdgG2DmaHandle;
void *sdgWrkPtr;

/* --- API do engine/dc que o jogo chama (HUD de depuração, 16:9, sprites) --- */

void zlog(const char *what, const char *name, int value);
void zlogd(const char *what, const char *name, int value);
#define STUB(name) int name() { zlog("stub", #name, (int)__builtin_return_address(0)); return 0; }

/* HUD de desempenho/depuração do engine/dc/overlay.c: desligado */
STUB(overlay_draw)
STUB(overlay_end)
STUB(overlay_mark)
STUB(overlay_note)
STUB(overlay_pad)
STUB(overlay_page)
/* sa_present_mode / sa_present_window: sa_mode tem 4 bytes (aspect, rate, held, reserved).
 * Copiar os 4 bytes habilita port_split_wanted = TRUE quando asked->rate == 60 (TOGGLE_FAST). */
int sa_present_mode(void *engine, const unsigned int *asked, unsigned int *applied)
{
    (void)engine;
    if (asked != 0 && applied != 0) {
        *applied = *asked;
    }
    return 0;
}
int sa_present_window(void *engine, unsigned int aspect)
{
    (void)engine;
    (void)aspect;
    return 0;
}
STUB(save_queue_cursor)
STUB(restore_queue_cursor)
/* FlashROM PlayTime (sg_uf.h): o jogo desliga no boot com ufAutoSynch(0) (history.c:39) */
int ufAutoSynch(unsigned int count)
{
    (void)count;
    return 1;
}
STUB(ufInitSystem)
STUB(ufPlayTime)
STUB(ufReadAllHead)
STUB(ufSynch)
/* pad_jump_buttons_signed: alias de dado para pad_jump_buttons (--defsym em game.mk; race.c:2155) */
STUB(SHZ_PREFETCH)

/* --- Tela LCD 48x32 (192 bytes, 1-bit MSB-first) da VMU do Dreamcast (sg_lcd.h) ---
 * Mantem o bitmap vivo em RAM desde o boot para que ligar TELA VMU (PIP) no menu
 * ao vivo mostre imediatamente o Chao/logo/puzzle atual sem esperar mudanca de cena. */
static unsigned char zvmu_bits[192];
static unsigned zvmu_seq;
static int zvmu_has_frame;

void pdLcdInit(void) {}
void pdLcdExit(void) {}

int pdLcdGetDirection(unsigned int port)
{
    (void)port;
    return 0; /* PDD_LCD_DIRECTION_NORMAL */
}

int pdVmsLcdIsReady(unsigned int port)
{
    return (port == 1u) ? 1 : 0; /* PDD_PORT_A1 */
}

int pdVmsLcdWrite1(unsigned int port, void *data)
{
    const unsigned char *src = (const unsigned char *)data;
    int i, changed = !zvmu_has_frame;

    if (port != 1u || src == 0) {
        return -2; /* PDD_LCDERR_NO_LCD */
    }
    for (i = 0; i < 192; i++) {
        if (zvmu_bits[i] != src[i]) {
            zvmu_bits[i] = src[i];
            changed = 1;
        }
    }
    if (changed) {
        zvmu_has_frame = 1;
        zvmu_seq++;
    }
    return 0; /* PDD_LCDERR_OK */
}

int pdVmsLcdWrite(unsigned int port, void *data, unsigned int flag)
{
    (void)flag;
    return pdVmsLcdWrite1(port, data);
}

const unsigned char *zvmu_lcd_peek(unsigned *out_seq)
{
    if (out_seq) {
        *out_seq = zvmu_seq;
    }
    return zvmu_has_frame ? zvmu_bits : 0;
}

/* o jogo parou de forma que não volta (arquivo ausente etc.): trava aqui */
void zshim_trap(const char *what);
void port_stop(const char *what, const char *name, unsigned int number)
{
    (void)name;
    (void)number;
    zshim_trap(what);
    for (;;) {
    }
}

/* luz "easy" do engine/dc: um vetor estático (o jogo só lê/escreve) */
static float easy_light[3];
float *port_easy_light(void)
{
    return easy_light;
}

/* sprites 3D: engine/dc/sprite.c (sabor Dreamcast, game.mk DC_SET) */

/* set count bytes at mem to value's low byte (src/system/math.h) */
void fill_bytes(void *mem, int value, int count)
{
    unsigned char *p = (unsigned char *)mem;
    unsigned int n = (unsigned int)count;

    while (n--) {
        *p++ = (unsigned char)value;
    }
}

/* qsort: ordenação por inserção em blocos (n pequeno nos usos do jogo) */
void qsort(void *base, unsigned int n, unsigned int size,
           int (*cmp)(const void *, const void *))
{
    unsigned char *a = (unsigned char *)base;
    unsigned int i, j, k;

    for (i = 1; i < n; i++) {
        for (j = i; j > 0 && cmp(a + (j - 1) * size, a + j * size) > 0; j--) {
            for (k = 0; k < size; k++) {
                unsigned char t = a[(j - 1) * size + k];

                a[(j - 1) * size + k] = a[j * size + k];
                a[j * size + k] = t;
            }
        }
    }
}

/* dados que o jogo acessa por nome e que o slice nativo reserva em zeros
 * (engine/native/stubs.txt, tipo "zeros"; lá 64 KB, aqui o tamanho do tipo). No DC vêm do
 * asm do Ninja e do Kamui. */
#define ZEROS(name, size) unsigned char name[size] __attribute__((aligned(32)))
/* tamanhos pelos tipos dos headers (com folga); os sem tipo conhecido, 4 KB */
ZEROS(_nj_cnk_easy_multilight_buffer_, 16 * 4);
ZEROS(_nj_cnk_easy_multilight_buffer_dst_, 32 * 4);
ZEROS(_nj_view_, 64);           /* NJS_VIEW *: ponteiro */
ZEROS(_nj_view_matrix_, 64);    /* NJS_MATRIX */
ZEROS(_nj_camera_matrix_, 64);  /* NJS_MATRIX */
ZEROS(_nj_light_control_, 4096);
ZEROS(_nj_light_material_, 1024);
ZEROS(_nj_light_queue_, 4096);
ZEROS(kmiCurrentListType, 64);
ZEROS(kmiCurrentListState, 256);
ZEROS(kmiCurrentVertexBuff, 64);
ZEROS(kmiDstVertexBuffer, 64);
ZEROS(kmiBackGroundPlaneFuncs, 18 * 4);

/* --- cadeia de interrupções (sg_chain.h): só o VBLANK existe --------------
 * O jogo registra tratadores (ADX, vsync do frame) e espera que rodem a cada
 * vblank; aqui rodam em native_vsync, antes de o controle voltar ao timer. */
#define CHAIN_MAX 16

struct chain {
    void (*func)(void *);
    void *arg;
    int used;
};

static struct chain chain[CHAIN_MAX];

void *syChainAddHandler(int event, void (*func)(void *), int priority, void *arg)
{
    int i;

    (void)event;
    (void)priority;
    for (i = 0; i < CHAIN_MAX; i++) {
        if (!chain[i].used) {
            chain[i].func = func;
            chain[i].arg = arg;
            chain[i].used = 1;
            return &chain[i];
        }
    }
    return 0;
}

void syChainDeleteHandler(void *handle)
{
    struct chain *c = (struct chain *)handle;

    if (c != 0) {
        c->used = 0;
    }
}

/* reset do jogo (zthreads.c): esquece os tratadores */
void zchain_reset(void)
{
    int i;

    for (i = 0; i < CHAIN_MAX; i++) {
        chain[i].used = 0;
    }
}

void zchain_run(void)
{
    int i;

    for (i = 0; i < CHAIN_MAX; i++) {
        if (chain[i].used && chain[i].func != 0) {
            chain[i].func(chain[i].arg);
        }
    }
}

/* --- memória (VMU) -----------------------------------------------------
 * Um cartão de 200 blocos de 512 bytes por drive. Os drives seguem o Shinobi:
 * A1, A2, B1, B2, C1, C2, D1, D2 = 0..7 (porta * 2 + encaixe). Cada cartão é
 * um arquivo do app, guardado inteiro pelo IFileMgr: sa1vmu.bin no A1 e
 * sa1vmu_<a-d><1|2>.bin nos outros (sa1vmu_b1.bin, ...). O A1 sempre existe
 * (vazio quando não há arquivo, e então o jogo começa um save novo); os outros
 * só existem se o arquivo existir. Só os drives do buInit ficam carregados, e
 * cada cartão ocupa uma alocação de ~100 KB do heap do BREW. O arquivo é lido
 * no buInit e regravado a cada save ou exclusão. As operações terminam na hora
 * (buStat fica pronto); as que o jogo espera pelo retorno (montagem, load,
 * save) avisam a função de término no próximo buExecServer, como a biblioteca.
 * A imagem do arquivo (cabeçalho, ícones, CRC) vem do vmsutil.c do decomp. */
#define VMU_BLOCK 512
#define VMU_BLOCKS 200
#define VMU_FILES 24
#define VMU_DRIVES 8
#define VMU_DRIVE 0 /* o A1, que sempre existe */
#define VMU_EXEC_FLAG 15 /* byte livre em vmu_entry.name[16] (nomes VMU tem <= 12 bytes) */
#define BUD_ERR_INVALID_PARAM_ ((int)0xffffff00)
#define BUD_ERR_NO_DISK_ ((int)0xffffff01)
#define BUD_ERR_DISK_FULL_ ((int)0xffffff04)
#define BUD_ERR_FILE_NOT_FOUND_ ((int)0xffffff05)
#define BUD_ERR_FILE_EXIST_ ((int)0xffffff06)
#define BUD_ERR_CANNOT_CREATE_ ((int)0xffffff08)
#define BUD_ERR_EXECFILE_EXIST_ ((int)0xffffff09)
#define BUD_ERR_ACCESS_DENIED_ ((int)0xffffff0b)

int zfile_size(const char *path);
int zfile_read(const char *path, void *dst, int cap);
int zfile_write(const char *path, const void *src, int len);
int zstrip_dlc_mode(void);
void zlog(const char *what, const char *name, int value);

static int is_hex_ch(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f');
}

static int is_download_entry(const char *s)
{
    return strncmp(s, "SONICADV_", 9) == 0 &&
           is_hex_ch(s[9]) && is_hex_ch(s[10]) && is_hex_ch(s[11]);
}

static int dlc_override_info(const char **out_name, const char **out_path, int *out_blocks)
{
    static const char *const names[8] = {
        "SONICADV_509", "SONICADV_505", "SONICADV_511", "SONICADV_510",
        "SONICADV_501", "SONICADV_504", "SONICADV_506", "SONICADV_508",
    };
    static const char *const paths_ud[8] = {
        "udata/dlc_509.vms", "udata/dlc_505.vms", "udata/dlc_511.vms", "udata/dlc_510.vms",
        "udata/dlc_501.vms", "udata/dlc_504.vms", "udata/dlc_506.vms", "udata/dlc_508.vms",
    };
    static const char *const paths_ro[8] = {
        "dlc/dlc_509.vms", "dlc/dlc_505.vms", "dlc/dlc_511.vms", "dlc/dlc_510.vms",
        "dlc/dlc_501.vms", "dlc/dlc_504.vms", "dlc/dlc_506.vms", "dlc/dlc_508.vms",
    };
    int m = zstrip_dlc_mode();
    const char *p;
    int sz;

    if (m < 1 || m > 8) {
        return 0;
    }
    p = paths_ud[m - 1];
    sz = zfile_size(p);
    if (sz <= 640) {
        p = paths_ro[m - 1];
        sz = zfile_size(p);
    }
    if (sz <= 640) {
        return 0;
    }
    *out_name = names[m - 1];
    *out_path = p;
    *out_blocks = (sz + VMU_BLOCK - 1) / VMU_BLOCK;
    return 1;
}

struct vmu_entry {
    char name[16];
    unsigned short first; /* bloco */
    unsigned short blocks;
    unsigned char time[8];
};
struct vmu_card {
    unsigned int magic;
    struct vmu_entry files[VMU_FILES];
    unsigned char data[VMU_BLOCKS * VMU_BLOCK];
};
#define VMU_MAGIC 0x31554d56u /* "VMU1" */
static struct vmu_card *vmu_cards[VMU_DRIVES];
static int vmu_find[VMU_DRIVES];
static int (*vmu_complete)(int drive, int op, int status, unsigned int param);
static int (*vmu_progress)(int drive, int op, int count, int max);
static int vmu_pending_op[VMU_DRIVES], vmu_pending_status[VMU_DRIVES];

static void vmu_open(int drive);

/* o cartão do drive, ou 0 sem cartão (ou fora do que o buInit carregou) */
static struct vmu_card *vmu_card(int drive)
{
    if (drive == VMU_DRIVE && vmu_cards[VMU_DRIVE] == 0 && zstrip_dlc_mode() > 0) {
        vmu_open(VMU_DRIVE);
    }
    return (drive >= 0 && drive < VMU_DRIVES) ? vmu_cards[drive] : 0;
}

/* sa1vmu.bin (A1) ou sa1vmu_<porta><encaixe>.bin; file leva 16 bytes */
static void vmu_file_name(int drive, char *file)
{
    if (drive == VMU_DRIVE) {
        memcpy(file, "sa1vmu.bin", 11);
        return;
    }
    memcpy(file, "sa1vmu_a1.bin", 14);
    file[7] = (char)('a' + drive / 2);
    file[8] = (char)('1' + drive % 2);
}

/* udata/<file> conforme o Zeebo Developer Guide 0.97 (§5.1 e §11.3: saves só em udata/);
 * path leva pelo menos 24 bytes */
static void vmu_udata_path(int drive, char *path)
{
    memcpy(path, "udata/", 6);
    vmu_file_name(drive, path + 6);
}

static void vmu_post(int drive, int op, int status)
{
    if (drive >= 0 && drive < VMU_DRIVES) {
        vmu_pending_op[drive] = op;
        vmu_pending_status[drive] = status;
    }
}

static int vmu_used(const struct vmu_card *c)
{
    int i;
    int used = 0;

    for (i = 0; i < VMU_FILES; i++) {
        if (c->files[i].name[0] != 0) {
            used += c->files[i].blocks;
        }
    }
    return used;
}

static struct vmu_entry *vmu_lookup(struct vmu_card *c, const char *name)
{
    int i;

    for (i = 0; i < VMU_FILES; i++) {
        if (c->files[i].name[0] != 0 && strncmp(c->files[i].name, name, 12) == 0) {
            return &c->files[i];
        }
    }
    return 0;
}

/* um arquivo de cartão feito à mão não pode apontar para fora dos 200 blocos */
static int vmu_sane(const struct vmu_card *c)
{
    int i;

    for (i = 0; i < VMU_FILES; i++) {
        if (c->files[i].name[0] != 0 &&
            (int)c->files[i].first + (int)c->files[i].blocks > VMU_BLOCKS) {
            return 0;
        }
    }
    return vmu_used(c) <= VMU_BLOCKS;
}

/* compacta a tabela e os dados: os arquivos ficam no começo da tabela e
 * contíguos nos blocos, na mesma ordem */
static void vmu_pack(struct vmu_card *c)
{
    int i;
    int n = 0;
    int at = 0;

    for (i = 0; i < VMU_FILES; i++) {
        if (c->files[i].name[0] != 0) {
            if (i != n) {
                c->files[n] = c->files[i];
                memset(&c->files[i], 0, sizeof c->files[i]);
            }
            n++;
        }
    }
    for (i = 0; i < n; i++) {
        struct vmu_entry *e = &c->files[i];

        if (e->first != at) {
            memmove(c->data + at * VMU_BLOCK, c->data + e->first * VMU_BLOCK,
                    (unsigned)e->blocks * VMU_BLOCK);
            e->first = (unsigned short)at;
        }
        at += e->blocks;
    }
}

static void vmu_store(int drive)
{
    char udata[24];
    char file[16];
    struct vmu_card *c = vmu_cards[drive];
    int bytes;
    int zfile_mkdir(const char *path);

    vmu_pack(c);
    c->magic = VMU_MAGIC;
    bytes = (int)(sizeof *c - sizeof c->data) + vmu_used(c) * VMU_BLOCK;
    vmu_udata_path(drive, udata);
    (void)zfile_mkdir("udata");
    if (zfile_write(udata, c, bytes) > 0) {
        zlogd("tbu", "cartao gravado em udata (bytes)", bytes);
        return;
    }
    vmu_file_name(drive, file);
    if (zfile_write(file, c, bytes) > 0) {
        zlogd("tbu", "cartao gravado na raiz fallback (bytes)", bytes);
        return;
    }
    zlogd("tbu", "ALERTA: falha ao gravar o cartao (drive)", drive);
}

static void vmu_close(int drive)
{
    if (vmu_cards[drive] != 0) {
        FREE(vmu_cards[drive]);
        vmu_cards[drive] = 0;
    }
}

/* carrega o cartão do drive: prefere udata/sa1vmu*.bin (padrão do console Zeebo) e cai
 * para sa1vmu*.bin na raiz do módulo (compatibilidade com cartões já existentes no zeebx);
 * sem arquivo (ou arquivo inválido) só o A1 existe */
static void vmu_open(int drive)
{
    char udata[24];
    char file[16];
    const char *src;
    struct vmu_card *c;
    int size;

    vmu_close(drive);
    vmu_udata_path(drive, udata);
    src = udata;
    size = zfile_size(udata);
    if (size <= 0) {
        vmu_file_name(drive, file);
        src = file;
        size = zfile_size(file);
    }
    if (drive != VMU_DRIVE && size <= 0) {
        return;
    }
    c = (struct vmu_card *)MALLOC(sizeof *c);
    if (c == 0) {
        zlog("bu", "sem memoria para o cartao", drive);
        return;
    }
    memset(c, 0, sizeof *c);
    if (size > 0) {
        zfile_read(src, c, (int)sizeof *c);
        if (c->magic != VMU_MAGIC || !vmu_sane(c)) {
            if (drive != VMU_DRIVE) {
                zlog("bu", "cartao invalido", drive);
                FREE(c);
                return;
            }
            memset(c, 0, sizeof *c);
        } else {
            zlogd("tbu", src == udata ? "cartao lido de udata (drive)"
                                      : "cartao lido da raiz legado (drive)", drive);
        }
    }
    vmu_cards[drive] = c;
    zlog("bu", "cartao: blocos usados", vmu_used(c));
    zlog("bu", "cartao: drive", drive);
}

int buInit(int capacity, int drives, void *work, void (*func)(void))
{
    int d;

    (void)capacity;
    (void)work;
    for (d = 0; d < VMU_DRIVES; d++) {
        vmu_pending_op[d] = 0;
        if (drives & (1 << d)) {
            vmu_open(d);
        } else {
            vmu_close(d);
        }
    }
    if (func != 0) {
        func();
    }
    for (d = 0; d < VMU_DRIVES; d++) {
        if (vmu_cards[d] != 0) {
            vmu_post(d, 1 /* BUD_OP_MOUNT */, 0);
        }
    }
    return 0;
}

void buSetCompleteCallback(int (*func)(int, int, int, unsigned int))
{
    vmu_complete = func;
}

void buSetProgressCallback(int (*func)(int, int, int, int))
{
    vmu_progress = func;
}

void buDisableServer(void)
{
}

void buExecServer(void)
{
    int d;

    for (d = 0; d < VMU_DRIVES; d++) {
        if (vmu_pending_op[d] != 0) {
            int op = vmu_pending_op[d];

            vmu_pending_op[d] = 0;
            if (vmu_complete != 0) {
                vmu_complete(d, op, vmu_pending_status[d], 0);
            }
        }
    }
}

int buStat(int drive)
{
    (void)drive;
    return 0; /* BUD_STAT_READY */
}

int buIsReady(int drive)
{
    /* como vmsfs_ismount: diferente de zero = montado. Antes devolvia 0 para o
     * A1 e 0xffffff01 (verdadeiro) para os outros: o jogo via o A1 como vazio e
     * os outros 7 slots como cartoes prontos, e a selecao caia fora do A1. */
    return vmu_card(drive) != 0 ? 1 : 0;
}

struct vmu_diskinfo {
    unsigned char volume[32];
    unsigned short total_blocks, total_user_blocks, free_blocks;
    unsigned short free_user_blocks, total_exe_blocks, free_exe_blocks;
    unsigned short block_size, icon_no;
    unsigned char time[8];
};

int buGetDiskInfo(int drive, struct vmu_diskinfo *info)
{
    struct vmu_card *c = vmu_card(drive);
    int free_blocks;

    memset(info, 0, sizeof *info);
    if (c == 0) {
        return BUD_ERR_NO_DISK_;
    }
    free_blocks = VMU_BLOCKS - vmu_used(c);
    info->total_blocks = 256;
    info->total_user_blocks = VMU_BLOCKS;
    info->free_blocks = (unsigned short)free_blocks;
    info->free_user_blocks = (unsigned short)free_blocks;
    info->total_exe_blocks = VMU_BLOCKS;
    info->free_exe_blocks = (unsigned short)free_blocks;
    info->block_size = VMU_BLOCK;
    return 0;
}

static int vmu_next(int drive, struct vmu_card *c, char *fname)
{
    const char *dname = 0, *dpath = 0;
    int dblk = 0;
    int has_dlc = dlc_override_info(&dname, &dpath, &dblk);

    if (fname != 0) {
        fname[0] = 0;
    }
    while (vmu_find[drive] < VMU_FILES) {
        struct vmu_entry *e = &c->files[vmu_find[drive]++];

        if (e->name[0] != 0) {
            if (has_dlc && is_download_entry(e->name)) {
                continue;
            }
            memcpy(fname, e->name, 12);
            fname[12] = 0;
            return 0;
        }
    }
    if (has_dlc && vmu_find[drive] == VMU_FILES) {
        vmu_find[drive] = VMU_FILES + 1;
        memcpy(fname, dname, 13);
        return 0;
    }
    return BUD_ERR_FILE_NOT_FOUND_;
}

int buFindFirstFile(int drive, char *fname)
{
    struct vmu_card *c = vmu_card(drive);

    if (c == 0) {
        return BUD_ERR_NO_DISK_;
    }
    vmu_find[drive] = 0;
    return vmu_next(drive, c, fname);
}

int buFindNextFile(int drive, char *fname)
{
    struct vmu_card *c = vmu_card(drive);

    if (c == 0) {
        return BUD_ERR_NO_DISK_;
    }
    return vmu_next(drive, c, fname);
}

int buGetFileSize(int drive, const char *fname)
{
    struct vmu_card *c = vmu_card(drive);
    struct vmu_entry *e;
    const char *dname = 0, *dpath = 0;
    int dblk = 0;

    if (c == 0) {
        return BUD_ERR_NO_DISK_;
    }
    if (dlc_override_info(&dname, &dpath, &dblk) && strncmp(fname, dname, 12) == 0) {
        return dblk;
    }
    e = vmu_lookup(c, fname);
    return e != 0 ? e->blocks : BUD_ERR_FILE_NOT_FOUND_;
}

int buIsExistFile(int drive, const char *fname)
{
    struct vmu_card *c = vmu_card(drive);
    const char *dname = 0, *dpath = 0;
    int dblk = 0;

    if (c == 0) {
        return BUD_ERR_NO_DISK_;
    }
    if (dlc_override_info(&dname, &dpath, &dblk) && strncmp(fname, dname, 12) == 0) {
        return 0;
    }
    return vmu_lookup(c, fname) != 0 ? 0 : BUD_ERR_FILE_NOT_FOUND_;
}

int buLoadFile(int drive, const char *fname, void *buf, unsigned int nblock)
{
    struct vmu_card *c = vmu_card(drive);
    struct vmu_entry *e;
    const char *dname = 0, *dpath = 0;
    int dblk = 0;

    if (c == 0) {
        return BUD_ERR_NO_DISK_;
    }
    if (dlc_override_info(&dname, &dpath, &dblk) && strncmp(fname, dname, 12) == 0) {
        unsigned int max_b = (unsigned int)dblk;
        int want_bytes;

        if (nblock > max_b) {
            nblock = max_b;
        }
        want_bytes = (int)(nblock * VMU_BLOCK);
        memset(buf, 0, (unsigned int)want_bytes);
        (void)zfile_read(dpath, buf, want_bytes);
        vmu_post(drive, 11, 0);
        return 0;
    }
    e = vmu_lookup(c, fname);
    if (e == 0) {
        vmu_post(drive, 11 /* BUD_OP_LOADFILE */, BUD_ERR_FILE_NOT_FOUND_);
        return BUD_ERR_FILE_NOT_FOUND_;
    }
    if (nblock > e->blocks) {
        nblock = e->blocks;
    }
    memcpy(buf, c->data + e->first * VMU_BLOCK, nblock * VMU_BLOCK);
    vmu_post(drive, 11, 0);
    return 0;
}

int buSaveFile(int drive, const char *fname, const void *buf, unsigned int nblock,
               void *time, unsigned int flag)
{
    struct vmu_card *c = vmu_card(drive);
    struct vmu_entry *e;
    int i;

    (void)flag;
    if (c == 0) {
        return BUD_ERR_NO_DISK_;
    }
    e = vmu_lookup(c, fname);
    if (vmu_used(c) - (e != 0 ? e->blocks : 0) + (int)nblock > VMU_BLOCKS) {
        vmu_post(drive, 12, BUD_ERR_DISK_FULL_); /* sem espaço */
        return BUD_ERR_DISK_FULL_;
    }
    if (e != 0) {
        e->name[0] = 0; /* substitui */
    }
    vmu_pack(c);
    e = 0;
    for (i = 0; i < VMU_FILES && e == 0; i++) {
        if (c->files[i].name[0] == 0) {
            e = &c->files[i];
        }
    }
    if (e == 0) {
        vmu_post(drive, 12, BUD_ERR_DISK_FULL_);
        return BUD_ERR_DISK_FULL_;
    }
    /* entra no fim da tabela e dos blocos, já compactados */
    i = vmu_used(c);
    memset(e, 0, sizeof *e);
    strncpy(e->name, fname, 12);
    e->blocks = (unsigned short)nblock;
    e->first = (unsigned short)i;
    memcpy(c->data + e->first * VMU_BLOCK, buf, nblock * VMU_BLOCK);
    if (time != 0) {
        memcpy(e->time, time, 8);
    }
    vmu_store(drive);
    zlog("bu", "save", (int)nblock);
    if (vmu_progress != 0) {
        vmu_progress(drive, 12, (int)nblock, (int)nblock);
    }
    vmu_post(drive, 12, 0);
    return 0;
}

int buDeleteFile(int drive, const char *fname)
{
    struct vmu_card *c = vmu_card(drive);
    struct vmu_entry *e;

    if (c == 0) {
        return BUD_ERR_NO_DISK_;
    }
    e = vmu_lookup(c, fname);
    if (e == 0) {
        return BUD_ERR_FILE_NOT_FOUND_;
    }
    e->name[0] = 0;
    vmu_store(drive);
    vmu_post(drive, 7, 0);
    return 0;
}

static struct vmu_entry *vmu_exec_of(struct vmu_card *c)
{
    int i;

    for (i = 0; i < VMU_FILES; i++) {
        if (c->files[i].name[0] != 0 &&
            (c->files[i].name[VMU_EXEC_FLAG] != 0 ||
             strncmp(c->files[i].name, "SONICADV__VM", 12) == 0)) {
            return &c->files[i];
        }
    }
    return 0;
}

int buGetDiskFree(int drive, int type)
{
    struct vmu_card *c = vmu_card(drive);

    if (c == 0) {
        return BUD_ERR_NO_DISK_;
    }
    if (type == 1 /* BUD_FILETYPE_EXECUTABLE */ && vmu_exec_of(c) != 0) {
        return 0;
    }
    return VMU_BLOCKS - vmu_used(c);
}

int buFindExecFile(int drive, char *fname)
{
    struct vmu_card *c = vmu_card(drive);
    struct vmu_entry *e;

    if (c == 0) {
        return BUD_ERR_NO_DISK_;
    }
    e = vmu_exec_of(c);
    if (e == 0) {
        return BUD_ERR_FILE_NOT_FOUND_;
    }
    memcpy(fname, e->name, 12);
    fname[12] = 0;
    return 0;
}

int buLoadFileEx(int drive, const char *fname, void *buf, unsigned int first,
                 unsigned int nblock)
{
    struct vmu_card *c = vmu_card(drive);
    struct vmu_entry *e;

    if (c == 0) {
        return BUD_ERR_NO_DISK_;
    }
    e = vmu_lookup(c, fname);
    if (e == 0) {
        vmu_post(drive, 14 /* BUD_OP_LOADFILEEX */, BUD_ERR_FILE_NOT_FOUND_);
        return BUD_ERR_FILE_NOT_FOUND_;
    }
    if (first < e->blocks && nblock > 0) {
        unsigned int avail = (unsigned int)e->blocks - first;

        if (nblock > avail) {
            nblock = avail;
        }
        memcpy(buf, c->data + (e->first + first) * VMU_BLOCK, nblock * VMU_BLOCK);
    }
    vmu_post(drive, 14, 0);
    return 0;
}

int buSaveExecFile(int drive, const char *fname, const void *buf, unsigned int nblock,
                   void *time, unsigned int flag)
{
    struct vmu_card *c = vmu_card(drive);
    struct vmu_entry *e = 0;
    int i;

    (void)flag;
    if (c == 0) {
        return BUD_ERR_NO_DISK_;
    }
    if (vmu_used(c) + (int)nblock > VMU_BLOCKS) {
        vmu_post(drive, 13 /* BUD_OP_SAVEEXECFILE */, BUD_ERR_DISK_FULL_);
        return BUD_ERR_DISK_FULL_;
    }
    if (vmu_lookup(c, fname) != 0) {
        vmu_post(drive, 13, BUD_ERR_FILE_EXIST_);
        return BUD_ERR_FILE_EXIST_;
    }
    if (vmu_exec_of(c) != 0) {
        vmu_post(drive, 13, BUD_ERR_EXECFILE_EXIST_);
        return BUD_ERR_EXECFILE_EXIST_;
    }
    vmu_pack(c);
    for (i = 0; i < VMU_FILES && e == 0; i++) {
        if (c->files[i].name[0] == 0) {
            e = &c->files[i];
        }
    }
    if (e == 0) {
        vmu_post(drive, 13, BUD_ERR_CANNOT_CREATE_);
        return BUD_ERR_CANNOT_CREATE_;
    }
    i = vmu_used(c);
    memset(e, 0, sizeof *e);
    strncpy(e->name, fname, 12);
    e->name[VMU_EXEC_FLAG] = 1;
    e->blocks = (unsigned short)nblock;
    e->first = (unsigned short)i;
    memcpy(c->data + e->first * VMU_BLOCK, buf, nblock * VMU_BLOCK);
    if (time != 0) {
        memcpy(e->time, time, 8);
    }
    vmu_store(drive);
    zlog("bu", "save exec", (int)nblock);
    if (vmu_progress != 0) {
        vmu_progress(drive, 13, (int)nblock, (int)nblock);
    }
    vmu_post(drive, 13, 0);
    return 0;
}

int buRewriteExecFile(int drive, const char *fname, const void *buf,
                      unsigned int first, unsigned int nblock)
{
    struct vmu_card *c = vmu_card(drive);
    struct vmu_entry *e;

    if (c == 0) {
        return BUD_ERR_NO_DISK_;
    }
    e = vmu_lookup(c, fname);
    if (e == 0) {
        vmu_post(drive, 20 /* BUD_OP_REWRITEEXECFILE */, BUD_ERR_FILE_NOT_FOUND_);
        return BUD_ERR_FILE_NOT_FOUND_;
    }
    if (e->name[VMU_EXEC_FLAG] == 0 && strncmp(e->name, "SONICADV__VM", 12) != 0) {
        vmu_post(drive, 20, BUD_ERR_ACCESS_DENIED_);
        return BUD_ERR_ACCESS_DENIED_;
    }
    if (first >= e->blocks || nblock > (unsigned int)e->blocks - first) {
        vmu_post(drive, 20, BUD_ERR_INVALID_PARAM_);
        return BUD_ERR_INVALID_PARAM_;
    }
    memcpy(c->data + (e->first + first) * VMU_BLOCK, buf, nblock * VMU_BLOCK);
    vmu_store(drive);
    vmu_post(drive, 20, 0);
    return 0;
}

/* modo de som (mono/estereo, menu de opcoes em modules/advertise/sound_config.c) */
static int zcfg_sound_mode;

int syCfgSetSoundMode(int mode)
{
    zcfg_sound_mode = mode;
    return 0;
}

int syCfgGetSoundMode(int *mode)
{
    if (mode != 0) {
        *mode = zcfg_sound_mode;
    }
    return 0;
}

/* --- registro da ROM de boot (kbCfg*) ------------------------------------
 * download_read (src/object/download.c) e mail.c leem o id (8 bytes) e a área
 * (1 caractere, no byte 10) do registro de kbCfgGetId, e sybtcfg.c as
 * configurações 16 bytes adiante. O stub gerado devolvia 0, e ler o byte 10 do
 * endereço 0 para a emulação. A área '0' admite todos os eventos do Bucanero
 * (a máscara de área de cada arquivo tem o bit do dígito: '0' JP, '1' US,
 * '2' EU), e o id é fixo. */
static unsigned char kb_record[32] = {'S', 'A', '1', 'Z', 'E', 'E', 'B', 'O', 0, 0, '0'};

void kbCfgIni(int which)
{
    (void)which;
}

void *kbCfgGetId(void)
{
    return kb_record;
}

/* --- memória flash do console (configuração de internet, src/save/mail.c) ---
 * Não há flash: fmMngInit falha e o jogo segue sem a configuração. O stub
 * gerado devolvia 0 (sucesso) e o servidor nunca terminava a leitura. */
int fmMngInit(int partition, void *work)
{
    (void)partition;
    (void)work;
    return -1;
}

int fmMngExecServer(void)
{
    return 3; /* FMD_STAT_ERR */
}

/* o trial.c dos menus chama estas duas do 1ST_READ pelos nomes menus_, sem
 * protótipo: cada argumento vem como int (engine/native/shim.c faz o mesmo) */
void set_character_number(short number);
void stage_set_stage_act(unsigned char stage, unsigned char act);

void menus_set_character_number(int number)
{
    set_character_number((short)number);
}

void menus_set_stage_act(int stage, int act)
{
    stage_set_stage_act((unsigned char)stage, (unsigned char)act);
}
