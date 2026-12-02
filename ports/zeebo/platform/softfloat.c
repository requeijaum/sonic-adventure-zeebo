/* sa1hello — transcendentais em float sem libm.
 *
 * Implementacoes adaptadas de ../zeebo_demoscene/src/mat4.c (provas no
 * emulador e mesma precisao sub-pixel a 640x480): Taylor de 7a ordem com
 * reducao de quadrante para seno/cosseno, tangente como razao, raiz por
 * chute de meio-expoente + 4 iteracoes de Newton. Nomes padrao C99 para
 * satisfazer o w3dGraphics.cpp real do core.
 */

static float ajusta(float x)
{
    const float dois_pi = 6.28318530718f;
    const float meio_pi = 3.14159265359f;

    while (x >  meio_pi) x -= dois_pi;
    while (x < -meio_pi) x += dois_pi;
    return x;
}

static float meio_seno(float x)
{
    float x2 = x * x;
    return x * (1.0f + x2 * (-0.16666667f +
                    x2 * (0.008333333f + x2 * (-0.00019841270f))));
}

static float seno_base(float x)
{
    const float meio_pi = 1.57079632679f;
    const float pi      = 3.14159265359f;

    x = ajusta(x);
    if (x >  meio_pi) x =  pi - x;
    else if (x < -meio_pi) x = -pi - x;
    return meio_seno(x);
}

float sinf(float x)
{
    return seno_base(x);
}

float cosf(float x)
{
    return seno_base(x + 1.57079632679f);
}

float tanf(float x)
{
    float c = cosf(x);
    if (c == 0.0f)
        return 0.0f;
    return sinf(x) / c;
}

/* Raiz quadrada IEEE-754 exata e inversa rapida 1/sqrt(x) em inteiros de 32 bits (UMULL ARMv6):
 * - LUT Q16 de 64 entradas (128 B, cabe em 4 linhas do L1 D-cache do ARM1136) da 8 bits iniciais;
 * - 2 iteracoes de Newton-Raphson em Q30 usando apenas multiplicacao 32x32->64 (UMULL, 0 divisoes);
 * - Para sqrtf: 1 verificacao inteira s*s + s < target garante arredondamento IEEE-754 bit-exato! */
static const unsigned short rsqrt_lut16[64] = {
    65030u, 64052u, 63117u, 62222u, 61363u, 60540u, 59748u, 58987u,
    58254u, 57548u, 56867u, 56210u, 55574u, 54960u, 54366u, 53791u,
    53233u, 52693u, 52169u, 51660u, 51165u, 50685u, 50218u, 49763u,
    49321u, 48890u, 48470u, 48061u, 47663u, 47273u, 46894u, 46523u,
    45983u, 45292u, 44630u, 43997u, 43390u, 42808u, 42248u, 41710u,
    41192u, 40693u, 40211u, 39746u, 39297u, 38863u, 38443u, 38036u,
    37642u, 37260u, 36889u, 36529u, 36179u, 35840u, 35509u, 35188u,
    34875u, 34571u, 34274u, 33985u, 33703u, 33427u, 33159u, 32897u,
};

static unsigned int rsqrt_q30_core(unsigned int u, unsigned int *out_x_q29, int *out_unb, int *out_odd)
{
    int e = (int)((u >> 23) & 0xffu);
    int unb = e - 127;
    int odd = unb & 1;
    unsigned int m = (u & 0x7fffffu) | 0x800000u;
    unsigned int idx = ((unsigned int)odd << 5) | ((u >> 18) & 31u);
    unsigned int x_q29 = m << (6 + odd);
    unsigned int r = (unsigned int)rsqrt_lut16[idx] << 14;
    int it;

    for (it = 0; it < 2; it++) {
        unsigned int r2 = (unsigned int)(((unsigned long long)r * r) >> 30);
        unsigned int xr2 = (unsigned int)(((unsigned long long)x_q29 * r2) >> 29);

        r = (unsigned int)(((unsigned long long)r * ((3u << 30) - xr2)) >> 31);
    }
    *out_x_q29 = x_q29;
    *out_unb = unb;
    *out_odd = odd;
    return r;
}

float sqrtf(float x)
{
    union { float f; unsigned int i; } u;
    unsigned int x_q29, r, s, m;
    unsigned long long target;
    int e, unb, odd;

    u.f = x;
    if ((u.i & 0x80000000u) != 0 || u.i == 0) {
        return 0.0f;
    }
    e = (int)((u.i >> 23) & 0xffu);
    if (e == 0) {
        return 0.0f;
    }
    if (e == 255) {
        return x;
    }
    r = rsqrt_q30_core(u.i, &x_q29, &unb, &odd);
    s = (unsigned int)(((unsigned long long)x_q29 * r) >> 36);
    m = (u.i & 0x7fffffu) | 0x800000u;
    target = (unsigned long long)m << (23 + odd);
    while ((unsigned long long)s * s + s < target) {
        s++;
    }
    while ((unsigned long long)s * s - s >= target) {
        s--;
    }
    u.i = ((unsigned int)(((unb - odd) >> 1) + 127) << 23) + (s - 0x800000u);
    return u.f;
}

/* Inversa da raiz (1/sqrt(x)) com ~24 bits de precisao em inteiros (0 chamadas soft-float, 0 divisao) */
float zmath_rsqrtf_fast(float x)
{
    union { float f; unsigned int i; } u;
    unsigned int x_q29, r, man;
    int e, unb, odd, out_e;

    u.f = x;
    if ((u.i << 1) == 0) { /* +0.0f ou -0.0f -> +-inf */
        u.i |= 0x7f800000u;
        return u.f;
    }
    if (u.i & 0x80000000u) { /* negativo -> NaN */
        u.i = 0x7fc00000u;
        return u.f;
    }
    e = (int)((u.i >> 23) & 0xffu);
    if (e == 0) { /* subnormal -> +inf em FTZ */
        u.i = 0x7f800000u;
        return u.f;
    }
    if (e == 255) { /* +inf -> 0, NaN -> NaN */
        return (u.i & 0x7fffffu) ? x : 0.0f;
    }
    r = rsqrt_q30_core(u.i, &x_q29, &unb, &odd);
    out_e = 126 - ((unb - odd) >> 1);
    if (r >= (1u << 30)) {
        man = 0;
        out_e++;
    } else {
        man = (r + 32u) >> 6;
        if (man >= (1u << 24)) {
            man = 0;
            out_e++;
        } else {
            man &= 0x7fffffu;
        }
    }
    if (out_e <= 0) {
        return 0.0f;
    }
    if (out_e >= 255) {
        u.i = 0x7f800000u;
        return u.f;
    }
    u.i = ((unsigned int)out_e << 23) | man;
    return u.f;
}

/* sa_fsca (engine/numeric/fast.c) e da tabela do jogo; no applet sozinho (sem o jogo) este fraco
 * cobre o link: no .mod o forte de ninja/zxmtrx.c vence */
__attribute__((weak)) void sa_fsca(unsigned int angle, float out[2])
{
    float a = (float)(angle & 0xffffu) * (6.28318530718f / 65536.0f);

    out[0] = sinf(a);
    out[1] = cosf(a);
}

__attribute__((weak)) float sa_fsrra(float a)
{
    return zmath_rsqrtf_fast(a);
}

float fabsf(float x)
{
    union { float f; unsigned int i; } u;

    u.f = x;
    u.i &= 0x7fffffffu;
    return u.f;
}
