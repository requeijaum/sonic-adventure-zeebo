/* transporte DC do traco SA1TRACE v1 (ports/trace): SCIF2 do SH-4 (a porta serial externa do Dreamcast).
 * So compila no build DC de investigacao (-DDREAMCAST -DSA1_TRACE); o build normal nao tem este objeto.
 * Registradores no alias P4 0xFFE80000 (manual SH7750, secao SCIF); o Flycast os modela em
 * core/hw/sh4/modules/serial.cpp e escreve cada byte de SCFTDR2 no console serial
 * (-config Debug:SerialConsoleEnabled=yes). Protocolo (igual no console e no Flycast):
 *   - espera SCFSR2.TDFE (0x20: FIFO de transmissao com espaco), com limite de giros;
 *   - escreve o byte em SCFTDR2;
 *   - le SCFSR2 e escreve de volta com TDFE e TEND em 0 (o Flycast so zera o que o ultimo read viu em 1,
 *     e mantem TDFE em 1 enquanto a FIFO tiver <= 8 bytes: o nivel TTRG=0 que o init escolhe).
 * Baud: SCBRR2 = 0 -> Pclk(50 MHz)/(32*(0+1)) = 1,5625 Mbaud (A-12): uma linha de ~260 bytes leva ~1,7 ms,
 * abaixo dos 4 ms por passo. Com SA1_TRACE_SCBRR (build) da para descer o baud.
 * Se o limite de giros estoura, o byte e escrito mesmo assim e o estouro conta em sa1_trace_dc_stalls. */
#if defined(DREAMCAST) && defined(SA1_TRACE)

#ifndef SA1_TRACE_HOST_TEST
#include <sh4zam/shz_xmtrx.h>
#endif

#ifndef SA1_SCIF_BASE
#define SA1_SCIF_BASE 0xFFE80000u
#endif
#ifndef SA1_TRACE_SCBRR
#define SA1_TRACE_SCBRR 0
#endif
#ifndef SA1_SCIF_SPIN
#define SA1_SCIF_SPIN 200000
#endif

#define SCIF_SCSMR2 (*(volatile unsigned short *)(SA1_SCIF_BASE + 0x00))
#define SCIF_SCBRR2 (*(volatile unsigned char *)(SA1_SCIF_BASE + 0x04))
#define SCIF_SCSCR2 (*(volatile unsigned short *)(SA1_SCIF_BASE + 0x08))
#define SCIF_SCFTDR2 (*(volatile unsigned char *)(SA1_SCIF_BASE + 0x0c))
#define SCIF_SCFSR2 (*(volatile unsigned short *)(SA1_SCIF_BASE + 0x10))
#define SCIF_SCFCR2 (*(volatile unsigned short *)(SA1_SCIF_BASE + 0x18))

#define SCFSR2_TEND 0x40u
#define SCFSR2_TDFE 0x20u
#define SCSCR2_TE 0x20u
#define SCFCR2_RFRST 0x02u
#define SCFCR2_TFRST 0x04u

void sa1_trace_out(const char *line, int len);

unsigned sa1_trace_dc_stalls;
unsigned sa1_trace_dc_bytes;

static int scif_ready;

static void scif_init(void)
{
    SCIF_SCSCR2 = 0;                           /* TE/RE desligados para configurar */
    SCIF_SCFCR2 = SCFCR2_RFRST | SCFCR2_TFRST; /* zera as duas FIFOs */
    SCIF_SCSMR2 = 0;                           /* 8N1, relogio Pclk/1 */
    SCIF_SCBRR2 = SA1_TRACE_SCBRR;
    SCIF_SCFCR2 = 0;                           /* TTRG = 0: TDFE com a FIFO em <= 8 bytes */
    SCIF_SCSCR2 = SCSCR2_TE;                   /* transmissor ligado */
    scif_ready = 1;
}

static void scif_putc(unsigned char c)
{
    unsigned spin = SA1_SCIF_SPIN;
    unsigned short sr;

    while (!((sr = SCIF_SCFSR2) & SCFSR2_TDFE)) {
        if (--spin == 0) {
            sa1_trace_dc_stalls++;
            break;
        }
    }
    SCIF_SCFTDR2 = c;
    sa1_trace_dc_bytes++;
    sr = SCIF_SCFSR2;
    SCIF_SCFSR2 = (unsigned short)(sr & ~(SCFSR2_TDFE | SCFSR2_TEND));
}

void sa1_trace_out(const char *line, int len)
{
    int i;

    if (!scif_ready) {
        scif_init();
    }
    for (i = 0; i < len; i++) {
        scif_putc((unsigned char)line[i]);
    }
}

#ifndef SA1_TRACE_HOST_TEST
/* src/draw/model.c (NONMATCHING, nao protegido por DREAMCAST) chama native_xmtrx(), que so o runner do PC
 * define; no DC o HEAD nao liga sem ele. Aqui devolve a XMTRX atual guardada em 16 floats, na mesma ordem
 * de njGetMatrix (shz_xmtrx_store_unaligned_4x4), que e o que o teste de z de draw_in_view le. So no
 * build de traco: o build DC normal nao tem este objeto (ver o achado no relatorio G3-B). */
float *native_xmtrx(void)
{
    static float m[16] __attribute__((aligned(8)));

    shz_xmtrx_store_unaligned_4x4(m);
    return m;
}
#endif

#endif /* DREAMCAST && SA1_TRACE */
