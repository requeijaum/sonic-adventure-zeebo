/* Host proof for ports/zeebo/zrz.c: its integer arithmetic against the SSE unit set as the game's FPSCR is
 * (round toward zero, flush a tiny result, denormal operands kept: engine/native/runner.c set_fpu).
 *
 *   cc -std=c17 -O2 -mfma -o test_zrz test_zrz.c ../../zrz.c && ./test_zrz [PAIRS]
 *
 * NaN results compare as NaN only. Operand mix: random bits, equal and near-equal exponents (the
 * cancellation cases), special values, denormals, and small integers. mutate.sh plants one-line defects in
 * a copy of zrz.c and requires this test to fail on each. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <immintrin.h>

uint32_t zrz_fadd(uint32_t, uint32_t);
uint32_t zrz_fsub(uint32_t, uint32_t);
uint32_t zrz_fmul(uint32_t, uint32_t);
uint32_t zrz_fdiv(uint32_t, uint32_t);
uint32_t zrz_i2f(int32_t);
uint32_t zrz_ui2f(uint32_t);
uint32_t zrz_fsqrt(uint32_t);
uint32_t zrz_fmaf(uint32_t, uint32_t, uint32_t);

static uint64_t rs = 0x9e3779b97f4a7c15ull;
static uint32_t rnd(void)
{
    rs ^= rs << 13;
    rs ^= rs >> 7;
    rs ^= rs << 17;
    return (uint32_t)(rs >> 16);
}

static float f_of(uint32_t u)
{
    float f;
    memcpy(&f, &u, 4);
    return f;
}
static uint32_t u_of(float f)
{
    uint32_t u;
    memcpy(&u, &f, 4);
    return u;
}
static int nan_bits(uint32_t u) { return (u << 1) > 0xff000000u; }

static const uint32_t special[] = {0x00000000, 0x80000000, 0x3f800000, 0xbf800000, 0x7f800000, 0xff800000,
                                   0x7fc00000, 0x00000001, 0x007fffff, 0x00800000, 0x80000001, 0x807fffff,
                                   0x7f7fffff, 0xff7fffff, 0x3f7fffff, 0x3f800001, 0x40000000, 0x34000000};

static uint32_t operand(int mode)
{
    uint32_t r = rnd();

    switch (mode & 7) {
    case 0: return r;
    case 1: return special[r % (sizeof special / 4)];
    case 2: return (r & 0x807fffff) | ((0x70 + (rnd() & 31)) << 23); /* moderate exponents */
    case 3: return (r & 0x807fffff) | ((rnd() % 5) << 23);          /* denormal and tiny */
    case 4: return u_of((float)((int32_t)(rnd() % 2001) - 1000));
    case 5: return (r & 0x807fffff) | (0x7f << 23);                  /* near 1 */
    case 6: return (r & 0x807fffff) | ((0xe8 + (rnd() & 15)) << 23); /* near overflow */
    default: return (r & 0x807fffff) | ((0x1 + (rnd() & 15)) << 23); /* near underflow */
    }
}

/* a partner for b close to a: same exponent or one off, the cancellation case */
static uint32_t near_of(uint32_t a)
{
    uint32_t e = (a >> 23) & 255;
    int k = (int)(rnd() % 5) - 2;
    uint32_t ne = (uint32_t)((int)e + k);

    if (ne > 254) {
        ne = e;
    }
    return ((rnd() & 0x80000000u) ^ 0) | (ne << 23) | (rnd() & 0x7fffff);
}

static long bad;
static void check(const char *op, uint32_t a, uint32_t b, uint32_t got, uint32_t want)
{
    if (got == want || (nan_bits(got) && nan_bits(want))) {
        return;
    }
    if (bad++ < 12) {
        printf("FALHA %s(%08x, %08x) = %08x, o SSE deu %08x\n", op, a, b, got, want);
    }
}

int main(int argc, char **argv)
{
    long n = argc > 1 ? atol(argv[1]) : 20000000L, i;
    unsigned csr = _mm_getcsr();

    _mm_setcsr((csr | (3u << 13) | (1u << 15)) & ~(1u << 6));
    for (i = 0; i < n; i++) {
        uint32_t a = operand((int)(i % 17 < 8 ? i : rnd())), b = operand((int)(i / 3 + rnd()));
        volatile float fa, fb, r;

        if (i % 5 == 0) {
            b = near_of(a);
        } else if (i % 5 == 1) {
            b = a ^ 0x80000000u ^ (rnd() % 3 == 0 ? (rnd() & 7) : 0); /* a + (-a), a - a, nearly */
        }
        fa = f_of(a), fb = f_of(b);
        {
            /* fmaf: c is anything, the negated product's neighbourhood (cancellation), or a far-off exponent */
            uint32_t c = operand((int)(i / 7 + rnd()));
            volatile float fc, q;

            if (i % 3 == 0) {
                volatile float pr = fa * fb;

                c = near_of(u_of(pr)) ^ (rnd() % 2 ? 0u : 0x80000000u);
                if (i % 9 == 0) {
                    c = u_of(pr) ^ 0x80000000u ^ (rnd() & 3);
                }
            }
            fc = f_of(c);
            q = _mm_cvtss_f32(_mm_fmadd_ss(_mm_set_ss(fa), _mm_set_ss(fb), _mm_set_ss(fc)));
            if (zrz_fmaf(a, b, c) != u_of(q) && !(nan_bits(zrz_fmaf(a, b, c)) && nan_bits(u_of(q)))) {
                if (bad++ < 12) {
                    printf("FALHA fmaf(%08x, %08x, %08x) = %08x, o FMA deu %08x\n", a, b, c, zrz_fmaf(a, b, c), u_of(q));
                }
            }
        }
        r = fa + fb;
        check("fadd", a, b, zrz_fadd(a, b), u_of(r));
        r = fa - fb;
        check("fsub", a, b, zrz_fsub(a, b), u_of(r));
        r = fa * fb;
        check("fmul", a, b, zrz_fmul(a, b), u_of(r));
        r = fa / fb;
        check("fdiv", a, b, zrz_fdiv(a, b), u_of(r));
        {
            int32_t s = (int32_t)a;
            volatile float v = (float)s;
            volatile float w = (float)(uint32_t)b;

            check("i2f", (uint32_t)s, 0, zrz_i2f(s), u_of(v));
            check("ui2f", b, 0, zrz_ui2f(b), u_of(w));
            {
                volatile float q = _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(fa)));

                check("fsqrt", a, 0, zrz_fsqrt(a), u_of(q));
            }
        }
    }
    _mm_setcsr(csr);
    printf("%ld pares x 8 operacoes: %ld falhas\n", n, bad);
    return bad != 0;
}
