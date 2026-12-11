/* Single-precision arithmetic as the Dreamcast's FPSCR does it, on the ARM11's integers: round toward zero,
 * and a tiny result (denormal) becomes a signed zero. The game's recorded demos only replay if its float
 * bits are the console's (annex/RESULTADOS.md): libgcc rounds to nearest. ZRZ=1 builds route
 * __aeabi_fadd/fsub/frsub/fmul/fdiv/i2f/ui2f here while a demo plays (zrz_wrap.S), and nothing else.
 *
 * Operates on bit patterns, integer ops only (a float op in here would call back into the wrapper).
 * NaNs are not bit-exact (a quiet NaN comes back); every other result is, proved on the host against the
 * SSE unit with MXCSR RC = toward zero, FTZ on, DAZ off (tests/zrz/test_zrz.c), which is what
 * engine/native/runner.c sets for the PC build's game thread. */
#include <stdint.h>

#define QNAN 0x7fc00000u
#define MAXF 0x7f7fffffu

typedef uint32_t u32;
typedef uint64_t u64;

static inline int is_nan(u32 x) { return (x << 1) > 0xff000000u; }

/* a result's bits from its sign, biased exponent and 24-bit mantissa (hidden bit set): overflow stops at
 * the largest float (round toward zero), a tiny result is a signed zero */
static inline u32 pack(u32 sign, int e, u32 mant)
{
    if (e >= 255) {
        return (sign << 31) | MAXF;
    }
    if (e <= 0) {
        return sign << 31;
    }
    return (sign << 31) | ((u32)e << 23) | (mant & 0x7fffff);
}

/* a finite nonzero float as m * 2^(e - 150) with m in [2^23, 2^24), denormals normalised */
static inline void unpack(u32 x, u32 *m, int *e)
{
    u32 mm = x & 0x7fffff;
    int ee = (int)((x >> 23) & 255);

    if (ee) {
        mm |= 0x800000;
    } else {
        ee = 1;
        while (!(mm & 0x800000)) {
            mm <<= 1;
            ee--;
        }
    }
    *m = mm;
    *e = ee;
}

static inline int top_bit(u64 v)
{
    int p = 0;

    if (v >> 32) {
        v >>= 32;
        p += 32;
    }
    if (v >> 16) {
        v >>= 16;
        p += 16;
    }
    if (v >> 8) {
        v >>= 8;
        p += 8;
    }
    if (v >> 4) {
        v >>= 4;
        p += 4;
    }
    if (v >> 2) {
        v >>= 2;
        p += 2;
    }
    if (v >> 1) {
        p += 1;
    }
    return p;
}

u32 zrz_fadd(u32 a, u32 b)
{
    u32 sa = a >> 31, sb = b >> 31;
    u32 ea = (a >> 23) & 255, eb = (b >> 23) & 255;
    u32 ma = a & 0x7fffff, mb = b & 0x7fffff;
    u64 m1, m2, r;
    int d, p, e;
    int st;
    u32 sign;

    if (ea == 255 || eb == 255) {
        if (is_nan(a) || is_nan(b)) {
            return QNAN;
        }
        if (ea == 255 && eb == 255) {
            return sa == sb ? a : QNAN;
        }
        return ea == 255 ? a : b;
    }
    if (ea) {
        ma |= 0x800000;
    } else {
        ea = 1;
    }
    if (eb) {
        mb |= 0x800000;
    } else {
        eb = 1;
    }
    if (ma == 0 && mb == 0) {
        return (sa & sb) << 31;
    }
    /* the larger magnitude first */
    if (ea < eb || (ea == eb && ma < mb)) {
        u32 t;

        t = sa, sa = sb, sb = t;
        t = ea, ea = eb, eb = t;
        t = ma, ma = mb, mb = t;
    }
    sign = sa;
    d = (int)(ea - eb);
    m1 = (u64)ma << 32;
    m2 = (u64)mb << 32;
    if (d >= 63) {
        st = m2 != 0;
        m2 = 0;
    } else if (d) {
        st = (m2 & (((u64)1 << d) - 1)) != 0;
        m2 >>= d;
    } else {
        st = 0;
    }
    if (sa == sb) {
        r = m1 + m2;
    } else {
        r = m1 - m2 - (u64)st;
        if (r == 0) {
            return 0; /* exact cancellation: +0 when rounding toward zero */
        }
    }
    p = top_bit(r);
    e = (int)ea + (p - 55);
    if (p >= 23) {
        r >>= p - 23;
    } else {
        r <<= 23 - p;
    }
    return pack(sign, e, (u32)r);
}

u32 zrz_fsub(u32 a, u32 b)
{
    if (is_nan(b)) {
        return QNAN;
    }
    return zrz_fadd(a, b ^ 0x80000000u);
}

u32 zrz_frsub(u32 a, u32 b)
{
    return zrz_fsub(b, a);
}

u32 zrz_fmul(u32 a, u32 b)
{
    u32 sign = (a ^ b) >> 31;
    u32 ma, mb;
    int ea, eb, e;
    u64 p;
    u32 mant;
    int a_inf = (a << 1) == 0xff000000u, b_inf = (b << 1) == 0xff000000u;
    int a_zero = (a << 1) == 0, b_zero = (b << 1) == 0;

    if (is_nan(a) || is_nan(b)) {
        return QNAN;
    }
    if (a_inf || b_inf) {
        if (a_zero || b_zero) {
            return QNAN;
        }
        return (sign << 31) | 0x7f800000u;
    }
    if (a_zero || b_zero) {
        return sign << 31;
    }
    unpack(a, &ma, &ea);
    unpack(b, &mb, &eb);
    p = (u64)ma * mb;
    e = ea + eb - 127;
    if (p >> 47) {
        mant = (u32)(p >> 24);
        e++;
    } else {
        mant = (u32)(p >> 23);
    }
    return pack(sign, e, mant);
}

u32 zrz_fdiv(u32 a, u32 b)
{
    u32 sign = (a ^ b) >> 31;
    u32 ma, mb;
    int ea, eb, e;
    u64 q;
    int a_inf = (a << 1) == 0xff000000u, b_inf = (b << 1) == 0xff000000u;
    int a_zero = (a << 1) == 0, b_zero = (b << 1) == 0;

    if (is_nan(a) || is_nan(b)) {
        return QNAN;
    }
    if (a_inf) {
        return b_inf ? QNAN : (sign << 31) | 0x7f800000u;
    }
    if (b_inf) {
        return sign << 31;
    }
    if (b_zero) {
        return a_zero ? QNAN : (sign << 31) | 0x7f800000u;
    }
    if (a_zero) {
        return sign << 31;
    }
    unpack(a, &ma, &ea);
    unpack(b, &mb, &eb);
    q = ((u64)ma << 24) / mb;
    e = ea - eb + 127;
    if (q >> 24) {
        q >>= 1;
    } else {
        e--;
    }
    return pack(sign, e, (u32)q);
}

u32 zrz_ui2f(u32 x)
{
    int p;

    if (!x) {
        return 0;
    }
    p = top_bit(x);
    return pack(0, 127 + p, p <= 23 ? x << (23 - p) : x >> (p - 23));
}

u32 zrz_i2f(int32_t x)
{
    u32 mag = x < 0 ? 0u - (u32)x : (u32)x;
    u32 r = zrz_ui2f(mag);

    return x < 0 ? r | 0x80000000u : r;
}

/* FSQRT: the root rounded toward zero. -0 is -0, a negative number is NaN */
u32 zrz_fsqrt(u32 x)
{
    u32 m;
    int e, e2;
    u64 v, r = 0, bit = (u64)1 << 46;

    if (is_nan(x)) {
        return QNAN;
    }
    if ((x << 1) == 0) {
        return x;
    }
    if (x >> 31) {
        return QNAN;
    }
    if ((x << 1) == 0xff000000u) {
        return x;
    }
    unpack(x, &m, &e);
    e2 = e - 127;
    if (e2 & 1) {
        m <<= 1;
        e2--;
    }
    v = (u64)m << 23;
    /* the integer root of v, bit by bit: r = floor(sqrt(v)) */
    while (bit > v) {
        bit >>= 2;
    }
    while (bit) {
        if (v >= r + bit) {
            v -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return pack(0, e2 / 2 + 127, (u32)r);
}

/* a * b + c in one rounding (SH-4 FMAC; the PC's FMA under the same MXCSR): exact sum of the 48-bit product and
 * the addend in a 64-bit window with a jammed sticky bit, then truncated. A zero sum is +0 (round toward zero) */
u32 zrz_fmaf(u32 a, u32 b, u32 c)
{
    u32 sp = (a ^ b) >> 31, sc = c >> 31;
    int a_inf = (a << 1) == 0xff000000u, b_inf = (b << 1) == 0xff000000u, c_inf = (c << 1) == 0xff000000u;
    int a_zero = (a << 1) == 0, b_zero = (b << 1) == 0, c_zero = (c << 1) == 0;
    u32 ma, mb, mc, sign, mant;
    int ea, eb, ec, lp, lc, l, d, t, e, sign_big, sign_small;
    u64 p, big, small, r;

    if (is_nan(a) || is_nan(b) || is_nan(c)) {
        return QNAN;
    }
    if (a_inf || b_inf) {
        if (a_zero || b_zero || (c_inf && sc != sp)) {
            return QNAN;
        }
        return (sp << 31) | 0x7f800000u;
    }
    if (c_inf) {
        return c;
    }
    if (a_zero || b_zero) {
        if (c_zero) {
            return sp == sc ? sp << 31 : 0u;
        }
        return ((c >> 23) & 255) ? c : sc << 31;
    }
    if (c_zero) {
        return zrz_fmul(a, b);
    }
    unpack(a, &ma, &ea);
    unpack(b, &mb, &eb);
    unpack(c, &mc, &ec);
    p = (u64)ma * mb;
    t = top_bit(p);
    lp = ea + eb - 300 + t;
    lc = ec - 150 + 23;
    if (lp >= lc) {
        l = lp;
        d = lp - lc;
        big = p << (62 - t);
        small = (u64)mc << (62 - 23);
        sign_big = (int)sp;
        sign_small = (int)sc;
    } else {
        l = lc;
        d = lc - lp;
        big = (u64)mc << (62 - 23);
        small = p << (62 - t);
        sign_big = (int)sc;
        sign_small = (int)sp;
    }
    if (d >= 64) {
        small = small != 0;
    } else if (d > 0) {
        u64 lost = small & (((u64)1 << d) - 1);

        small >>= d;
        if (lost) {
            small |= 1;
        }
    }
    if (sign_big == sign_small) {
        r = big + small;
        sign = (u32)sign_big;
    } else if (big >= small) {
        r = big - small;
        sign = (u32)sign_big;
    } else {
        r = small - big;
        sign = (u32)sign_small;
    }
    if (r == 0) {
        return 0;
    }
    t = top_bit(r);
    mant = t >= 23 ? (u32)(r >> (t - 23)) : (u32)(r << (23 - t));
    e = l + t + 65;
    return pack(sign, e, mant);
}
