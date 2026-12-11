/* teste de unidade do transporte DC no host: inclui sa1_trace_dc.c com o bloco de registradores em memoria
 * e faz de SCIF (serial.cpp do Flycast). Confere o init (TE, SCBRR2), um byte por escrita em SCFTDR2,
 * TDFE/TEND zerados depois de cada byte, ordem, nenhum byte perdido e o limite de giros sem TDFE. */
#include <stdio.h>
#include <string.h>
#include <stdint.h>

static uint8_t regs[0x40] __attribute__((aligned(4)));
#define DREAMCAST 1
#define SA1_TRACE_HOST_TEST 1
#define SA1_TRACE 1
#define SA1_SCIF_BASE ((uintptr_t)regs)
#include "sa1_trace_dc.c"

static char sink[1 << 16];
static int nsink;

int main(void)
{
    /* modelo por byte: o teste faz de SCIF (le SCFTDR2, religa TDFE como a FIFO com <= 8 bytes) */
    static const char *lines[] = {"SA1TRACE v1\n", "T 0 smp=0 on=1 l=0 r=0 x=0 y=0\n",
                                  "E 2580 smp=2580 h=deadbeefdeadbeef\n"};
    char expect[512];
    int ne = 0, i, fail = 0;
    unsigned prev_bytes = 0;

    memset(regs, 0, sizeof regs);
    /* SCFSR2 no reset do SH-4: 0x0060 */
    *(volatile unsigned short *)(regs + 0x10) = 0x60;
    for (i = 0; i < 3; i++) {
        int j, len = (int)strlen(lines[i]);

        memcpy(expect + ne, lines[i], (size_t)len);
        ne += len;
        for (j = 0; j < len; j++) {
            sa1_trace_out(lines[i] + j, 1);
            /* o modelo recebe o byte de SCFTDR2 */
            if (sa1_trace_dc_bytes != prev_bytes + 1) {
                fail++;
            }
            prev_bytes = sa1_trace_dc_bytes;
            sink[nsink++] = (char)regs[0x0c];
            /* depois do byte: o jogo deve ter zerado TDFE e TEND; o modelo (FIFO < 8) o religa */
            if (*(volatile unsigned short *)(regs + 0x10) & (SCFSR2_TDFE | SCFSR2_TEND)) {
                fail++;
            }
            *(volatile unsigned short *)(regs + 0x10) = 0x60;
        }
    }
    if (nsink != ne || memcmp(sink, expect, (size_t)ne)) {
        fail++;
    }
    if ((*(volatile unsigned short *)(regs + 0x08) & SCSCR2_TE) == 0 || regs[0x04] != SA1_TRACE_SCBRR) {
        fail++;
    }
    if (sa1_trace_dc_stalls) {
        fail++;
    }
    printf("test_scif: %d bytes, stalls=%u, falhas=%d\n", nsink, sa1_trace_dc_stalls, fail);
    /* TDFE nunca volta: o transporte nao pode travar (giro limitado) e conta o estouro */
    *(volatile unsigned short *)(regs + 0x10) = 0;
    sa1_trace_out("x", 1);
    if (sa1_trace_dc_stalls != 1) {
        printf("FALHA: estouro nao contado\n");
        fail++;
    }
    puts(fail ? "FALHOU" : "OK");
    return fail != 0;
}
