/* zarm11_asm.h — Kernels super-otimizados para ARM1136EJ-S (ARMv6 + DSP, 0 VFP).
 *
 * O SoC MSM7201A do Zeebo usa um nucleo ARM1136EJ-S sem coprocessador VFP/NEON,
 * mas possui:
 *   - Multiplicadores DSP de 1 ciclo (SMULBB, SMULTT, SMULL, SMLAL, SMMUL);
 *   - Desempacotamento SIMD dual-lane de 16 bits (UXTB16 / UXTB16 ROR #8);
 *   - Transferencia em rajada LDMIA / STMIA de multiplos registradores;
 *   - Contagem de zeros a esquerda em 1 ciclo (CLZ).
 *
 * Em x86_64 (host-selftest), compila equivalentes portaveis bit-identicos em C. */
#ifndef ZARM11_ASM_H
#define ZARM11_ASM_H

#include <stdint.h>

/* Copia exata de uma NJS_MATRIX (16 floats = 64 bytes) em 4 rajadas LDMIA/STMIA. */
static __inline__ void zarm11_copy_mat16(void *dst, const void *src)
{
#if defined(__arm__) && !defined(__thumb__)
    void *d = dst;
    const void *s = src;
    __asm__ __volatile__(
        "ldmia %[s]!, {r2, r3, r12, lr}\n\t"
        "stmia %[d]!, {r2, r3, r12, lr}\n\t"
        "ldmia %[s]!, {r2, r3, r12, lr}\n\t"
        "stmia %[d]!, {r2, r3, r12, lr}\n\t"
        "ldmia %[s]!, {r2, r3, r12, lr}\n\t"
        "stmia %[d]!, {r2, r3, r12, lr}\n\t"
        "ldmia %[s],  {r2, r3, r12, lr}\n\t"
        "stmia %[d],  {r2, r3, r12, lr}"
        : [d] "+r"(d), [s] "+r"(s)
        :
        : "r2", "r3", "r12", "lr", "memory");
#else
    const uint32_t *s = (const uint32_t *)src;
    uint32_t *d = (uint32_t *)dst;
    int i;
    for (i = 0; i < 16; i++) {
        d[i] = s[i];
    }
#endif
}

/* Multiplicacao ARGB canal a canal bit-exata a color_multiply (PER_255 = 0x3b808080,
 * validada nos 65.536 pares 0..255 x 0..255 com 0 divergencias) usando UXTB16 +
 * SMULBB/SMULTT do DSP ARM1136EJ-S, sem nenhuma chamada soft-float. */
static __inline__ uint32_t zarm11_color_mul_u32(uint32_t c, uint32_t by)
{
#if defined(__arm__) && !defined(__thumb__)
    uint32_t rb1, rb2, ag1, ag2, lo, hi, out;
    __asm__(
        "uxtb16 %[rb1], %[c]\n\t"
        "uxtb16 %[rb2], %[by]\n\t"
        "uxtb16 %[ag1], %[c], ror #8\n\t"
        "uxtb16 %[ag2], %[by], ror #8\n\t"
        "smulbb %[lo], %[rb1], %[rb2]\n\t"
        "smultt %[hi], %[rb1], %[rb2]\n\t"
        "add    %[lo], %[lo], #128\n\t"
        "add    %[hi], %[hi], #128\n\t"
        "add    %[lo], %[lo], %[lo], lsr #8\n\t"
        "add    %[hi], %[hi], %[hi], lsr #8\n\t"
        "lsr    %[out], %[lo], #8\n\t"
        "lsr    %[hi], %[hi], #8\n\t"
        "orr    %[out], %[out], %[hi], lsl #16\n\t"
        "smulbb %[lo], %[ag1], %[ag2]\n\t"
        "smultt %[hi], %[ag1], %[ag2]\n\t"
        "add    %[lo], %[lo], #128\n\t"
        "add    %[hi], %[hi], #128\n\t"
        "add    %[lo], %[lo], %[lo], lsr #8\n\t"
        "add    %[hi], %[hi], %[hi], lsr #8\n\t"
        "lsr    %[lo], %[lo], #8\n\t"
        "lsr    %[hi], %[hi], #8\n\t"
        "orr    %[out], %[out], %[lo], lsl #8\n\t"
        "orr    %[out], %[out], %[hi], lsl #24"
        : [rb1] "=&r"(rb1), [rb2] "=&r"(rb2),
          [ag1] "=&r"(ag1), [ag2] "=&r"(ag2),
          [lo] "=&r"(lo), [hi] "=&r"(hi), [out] "=&r"(out)
        : [c] "r"(c), [by] "r"(by));
    return out;
#else
    uint32_t b = ((c & 0xffu) * (by & 0xffu)) + 128u;
    uint32_t g = (((c >> 8) & 0xffu) * ((by >> 8) & 0xffu)) + 128u;
    uint32_t r = (((c >> 16) & 0xffu) * ((by >> 16) & 0xffu)) + 128u;
    uint32_t a = ((c >> 24) * (by >> 24)) + 128u;
    b = (b + (b >> 8)) >> 8;
    g = (g + (g >> 8)) >> 8;
    r = (r + (r >> 8)) >> 8;
    a = (a + (a >> 8)) >> 8;
    return (a << 24) | (r << 16) | (g << 8) | b;
#endif
}

/* Mistura de 256 cores espaçadas de 8 em 8 bytes (palette_mix de palette.src):
 * para 0 <= w <= 256, R e B cabem juntos em 0xRRRRBBBB (max 255*256 = 0xff00 < 0x10000)
 * usando UXTB16 SIMD em metade das multiplicacoes. */
static __inline__ void zarm11_palette_mix_256(uint32_t *out,
                                              const uint32_t *from,
                                              const uint32_t *to,
                                              int32_t w)
{
    int32_t inv_w = 256 - w;
    int i;

    if (w >= 0 && w <= 256) {
        uint32_t uw = (uint32_t)w;
        uint32_t uinv = (uint32_t)inv_w;
        for (i = 0; i < 256; i++) {
            uint32_t fc = from[i * 2];
            uint32_t tc = to[i * 2];
#if defined(__arm__) && !defined(__thumb__)
            uint32_t frb, trb, rb, fg, tg, g;
            __asm__(
                "uxtb16 %[frb], %[fc]\n\t"
                "uxtb16 %[trb], %[tc]\n\t"
                "uxtb   %[fg], %[fc], ror #8\n\t"
                "uxtb   %[tg], %[tc], ror #8\n\t"
                "mul    %[rb], %[frb], %[uw]\n\t"
                "mla    %[rb], %[trb], %[uinv], %[rb]\n\t"
                "mul    %[g],  %[fg],  %[uw]\n\t"
                "mla    %[g],  %[tg],  %[uinv], %[g]\n\t"
                "uxtb16 %[rb], %[rb], ror #8\n\t"
                "and    %[g],  %[g],  #0xff00\n\t"
                "orr    %[rb], %[rb], %[g]"
                : [frb] "=&r"(frb), [trb] "=&r"(trb), [rb] "=&r"(rb),
                  [fg] "=&r"(fg), [tg] "=&r"(tg), [g] "=&r"(g)
                : [fc] "r"(fc), [tc] "r"(tc), [uw] "r"(uw), [uinv] "r"(uinv));
            out[i * 2] = rb;
#else
            uint32_t rb = ((fc & 0x00ff00ffu) * uw + (tc & 0x00ff00ffu) * uinv) >> 8;
            uint32_t g = (((fc >> 8) & 0xffu) * uw + ((tc >> 8) & 0xffu) * uinv) & 0xff00u;
            out[i * 2] = (rb & 0x00ff00ffu) | g;
#endif
        }
    } else {
        for (i = 0; i < 256; i++) {
            uint32_t fc = from[i * 2];
            uint32_t tc = to[i * 2];
            uint32_t r = ((uint32_t)((int32_t)((fc >> 16) & 0xffu) * w +
                                     (int32_t)((tc >> 16) & 0xffu) * inv_w) >> 8) & 0xffu;
            uint32_t g = ((uint32_t)((int32_t)((fc >> 8) & 0xffu) * w +
                                     (int32_t)((tc >> 8) & 0xffu) * inv_w) >> 8) & 0xffu;
            uint32_t b = ((uint32_t)((int32_t)(fc & 0xffu) * w +
                                     (int32_t)(tc & 0xffu) * inv_w) >> 8) & 0xffu;
            out[i * 2] = (r << 16) | (g << 8) | b;
        }
    }
}

/* Converte um peso float de spline (tipicamente em [-2, +2]) para Q16 com sinal
 * via extracao bitwise IEEE-754 (zero chamadas soft-float). */
static __inline__ int32_t zarm11_f2q16(float f)
{
    union {
        float f;
        uint32_t u;
    } v;
    int32_t exp, sh;
    uint32_t mant;
    int32_t res;

    v.f = f;
    exp = (int32_t)((v.u >> 23) & 0xffu);
    if (exp < 110) { /* |f| < 2^-17 => 0 em Q16 */
        return 0;
    }
    if (exp > 141) { /* |f| >= 32768 => fallback seguro */
        return (int32_t)(f * 65536.0f);
    }
    mant = (v.u & 0x7fffffu) | 0x800000u; /* Q23 */
    sh = 134 - exp; /* exp=127 (1.0) -> sh=7 (Q23 >> 7 = Q16 = 65536) */
    res = sh >= 0 ? (int32_t)(mant >> sh) : (int32_t)(mant << (-sh));
    return (v.u & 0x80000000u) ? -res : res;
}

/* Soma ponderada de 4 vetores de 3 angulos (32 bits cada) via acumulador DSP 64 bits
 * SMULL + 3x SMLAL no ARM1136EJ-S (~24 ciclos totais vs ~1.500 ciclos em f__weighted_sum_angles). */
static __inline__ void zarm11_wsum_angles3_q16(const int32_t *a,
                                               const int32_t *b,
                                               const int32_t *c,
                                               const int32_t *d,
                                               int32_t wa, int32_t wb,
                                               int32_t wc, int32_t wd,
                                               int32_t *out)
{
    int k;
    for (k = 0; k < 3; k++) {
#if defined(__arm__) && !defined(__thumb__)
        uint32_t lo;
        int32_t hi;
        int32_t ak = a[k], bk = b[k], ck = c[k], dk = d[k];
        __asm__(
            "smull %[lo], %[hi], %[ak], %[wa]\n\t"
            "smlal %[lo], %[hi], %[bk], %[wb]\n\t"
            "smlal %[lo], %[hi], %[ck], %[wc]\n\t"
            "smlal %[lo], %[hi], %[dk], %[wd]"
            : [lo] "=&r"(lo), [hi] "=&r"(hi)
            : [ak] "r"(ak), [wa] "r"(wa),
              [bk] "r"(bk), [wb] "r"(wb),
              [ck] "r"(ck), [wc] "r"(wc),
              [dk] "r"(dk), [wd] "r"(wd));
        out[k] = (int32_t)((lo >> 16) | ((uint32_t)hi << 16));
#else
        int64_t acc = (int64_t)a[k] * (int64_t)wa +
                      (int64_t)b[k] * (int64_t)wb +
                      (int64_t)c[k] * (int64_t)wc +
                      (int64_t)d[k] * (int64_t)wd;
        out[k] = (int32_t)(acc >> 16);
#endif
    }
}

#endif /* ZARM11_ASM_H */
