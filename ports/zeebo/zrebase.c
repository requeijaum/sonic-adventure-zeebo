#include "zrebase.h"

/* arena de RAM do Dreamcast (ver zrebase.h) */
unsigned char zdc_ram[ZDC_RAM_SIZE];

/* toca o começo e o fim da arena: prova que o bss de 16 MB está mapeado */
int zdc_selftest(void)
{
    zdc_ram[0] = 0x5a;
    zdc_ram[ZDC_RAM_SIZE - 1] = 0xa5;
    return zdc_ram[0] == 0x5a && zdc_ram[ZDC_RAM_SIZE - 1] == 0xa5 &&
           ZDC(0x8ceffffc) == (unsigned long)&zdc_ram[ZDC_RAM_SIZE - 4] &&
           ZDC(0x0cb48000) == (unsigned long)&zdc_ram[0xbc000] &&
           ZDC(0x0c950000) == (unsigned long)&zdc_ram[0x40000] &&
           /* ponteiros de fim de area (um depois do ultimo byte) sao enderecos validos do
            * jogo: WORK_AREA_END - tamanho le o PVM no fim da area (TITLE.PRS). Mapeados no
            * poco, a leitura de 294 KB caia abaixo da arena e corrompia o .bss vizinho */
           ZDC(0x0cf00000) == (unsigned long)&zdc_ram[ZDC_RAM_SIZE] &&
           ZDC(0x0cf00000) - 0x47e72ul >= ZDC(0x0cadc000) &&
           ZDC(0x0c940000) == (unsigned long)&zdc_ram[0x40000] &&
           ZDC(0x0cadc000) == (unsigned long)&zdc_ram[0x50000];
}

/* a tabela de falas do campo (struct field_messages, adv00/crowd.c) fica no
 * endereço fixo do DC (0x0cb48000) dentro da arena: o arquivo ss_mes_*.bin é
 * lido inteiro ali e seus ponteiros internos são do DC (zgdfs.c os reloca).
 * O 1ST_READ não a define; os programas de campo a leem por nome. */
#ifdef __ZX86__
#define ZSYM(s) "_" s /* i686 PE decora os simbolos C */
#else
#define ZSYM(s) s
#endif
__asm__(".globl " ZSYM("field_messages") "\n"
        ".set " ZSYM("field_messages") ", " ZSYM("zdc_ram") " + 0xbc000\n"); /* ZDC_OFF(0x0cb48000), conferido no selftest */

/* shtpath1/2.PRS (Sky Chase), ja descomprimido em EXTRA_AREA: a primeira palavra
 * e cada cena {kind, path, begin, end} trazem ponteiros absolutos do DC. Anda as
 * cenas como create_actors (ate path == 0) e os troca pelo endereco ARM. Pode
 * rodar de novo: so mexe no que ainda aponta para a arena do DC. */
static int zsht_dc(unsigned long v)
{
    unsigned long a = v & 0x1fffffffu;

    return ((v >> 29) == 0 || (v >> 29) == 4) && a >= ZDC_RAM_BASE + 0x0c000000u &&
           a < 0x0d000000u;
}

void zshooting_fix(void *file)
{
    unsigned long *w = (unsigned long *)file;
    unsigned long *s;
    int k;

    if (zsht_dc(w[0])) {
        w[0] = ZDC(w[0]);
    }
    for (s = (unsigned long *)w[0]; s[1] != 0; s += 4) {
        for (k = 1; k < 4; k++) {
            if (zsht_dc(s[k])) {
                s[k] = ZDC(s[k]);
            }
        }
    }
}

/* Rebase estrutural da arvore NJS_OBJECT/NJS_MODEL/NJS_MESHSET descompactada por
 * download_load_model (DLCs sazonais do Dreamcast em MODEL_A_BUFFER / MODEL_B_BUFFER). */
static void zdl_fix_obj(unsigned long *o, int depth)
{
    if (o == 0 || depth > 64) {
        return;
    }
    if (zsht_dc(o[1])) {
        unsigned long *m = (unsigned long *)ZDC(o[1]);
        unsigned int nms, i;

        o[1] = (unsigned long)m;
        if (zsht_dc(m[0])) m[0] = ZDC(m[0]);
        if (zsht_dc(m[1])) m[1] = ZDC(m[1]);
        if (zsht_dc(m[4])) m[4] = ZDC(m[4]);
        nms = m[5] & 0xffffu;
        if (zsht_dc(m[3])) {
            unsigned long *ms = (unsigned long *)ZDC(m[3]);

            m[3] = (unsigned long)ms;
            for (i = 0; i < nms; i++, ms += 6) {
                int f;

                for (f = 1; f <= 5; f++) {
                    if (zsht_dc(ms[f])) {
                        ms[f] = ZDC(ms[f]);
                    }
                }
            }
        }
    }
    if (zsht_dc(o[11])) {
        o[11] = ZDC(o[11]);
        zdl_fix_obj((unsigned long *)o[11], depth + 1);
    }
    if (zsht_dc(o[12])) {
        o[12] = ZDC(o[12]);
        zdl_fix_obj((unsigned long *)o[12], depth + 1);
    }
}

void zdownload_model_fix(void *buf)
{
    unsigned long *w = (unsigned long *)buf;

    if (w != 0 && zsht_dc(w[0])) {
        w[0] = ZDC(w[0]);
        zdl_fix_obj((unsigned long *)w[0], 0);
    }
}
