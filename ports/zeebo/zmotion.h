/* zmotion.h — interpolacao esqueletica/angular em ponto fixo Q16 e LUT 1/span
 * para ARM11 sem VFP (compartilhada por njMotSrc.c, njMotLinkSrc.c e pose.c). */
#ifndef SA1Z_ZMOTION_H
#define SA1Z_ZMOTION_H

extern int zstrip_anim_mode(void);
extern int zstrip_weld_enabled(void);
extern int zmot_step_far;
extern int zlive_hierarchy_in_view(const void *obj, const void *mot, float pad, int *out_step_far);
extern int zlive_point_in_view(float x, float y, float z, float radius);

extern int demo_playing __attribute__((weak));

/* demo gravada (attract): a animacao segue o float do jogo (t por FSRRA ao quadrado, lerp de Angle em float), sem o
 * Q16 e sem os saltos de passo por distancia, para a demo bater com o PC/Dreamcast. Fora da demo, o ponto fixo */
#ifdef ZEEBO_EXACT_DEMO
static inline int zmot_exact(void)
{
    return &demo_playing != 0 && demo_playing != 0;
}
#else
/* build sem ZEXACT (o normal): o caminho rapido de sempre, sem leitura de demo_playing */
static inline int zmot_exact(void)
{
    return 0;
}
#endif

/* t exato do ultimo zmot_calc_t_q16 (modo exato): o lerp seguinte o le */
static float zmot_t_ex;

static const unsigned int zmot_inv_span_q16[65] = {
    0u,     65536u, 32768u, 21845u, 16384u, 13107u, 10923u, 9362u,
    8192u,  7282u,  6554u,  5958u,  5461u,  5041u,  4681u,  4369u,
    4096u,  3855u,  3641u,  3449u,  3277u,  3121u,  2979u,  2849u,
    2731u,  2621u,  2521u,  2427u,  2341u,  2260u,  2185u,  2114u,
    2048u,  1986u,  1928u,  1872u,  1820u,  1771u,  1725u,  1680u,
    1638u,  1598u,  1560u,  1524u,  1489u,  1456u,  1425u,  1394u,
    1365u,  1337u,  1311u,  1285u,  1260u,  1237u,  1214u,  1192u,
    1170u,  1150u,  1130u,  1111u,  1092u,  1074u,  1057u,  1040u,
    1024u,
};

static const float zmot_inv_span_f[65] = {
    0.0f,         1.0f,         0.5f,         0.33333334f,  0.25f,
    0.2f,         0.16666667f,  0.14285715f,  0.125f,       0.11111111f,
    0.1f,         0.09090909f,  0.083333336f, 0.07692308f,  0.071428575f,
    0.06666667f,  0.0625f,      0.05882353f,  0.055555556f, 0.05263158f,
    0.05f,        0.04761905f,  0.045454547f, 0.04347826f,  0.041666668f,
    0.04f,        0.03846154f,  0.037037037f, 0.035714287f, 0.03448276f,
    0.033333335f, 0.032258064f, 0.03125f,     0.030303031f, 0.029411765f,
    0.028571429f, 0.027777778f, 0.027027028f, 0.02631579f,  0.025641026f,
    0.025f,       0.024390243f, 0.023809524f, 0.023255814f, 0.022727273f,
    0.022222223f, 0.02173913f,  0.021276595f, 0.020833334f, 0.020408163f,
    0.02f,        0.019607844f, 0.01923077f,  0.018867925f, 0.018518519f,
    0.018181818f, 0.017857144f, 0.01754386f,  0.01724138f,  0.016949153f,
    0.016666668f, 0.016393442f, 0.016129032f, 0.015873017f, 0.015625f,
};

/* Converte IEEE-754 float para Q16 inteiro sem nenhuma chamada soft-float */
static inline int zmot_float_to_q16(float f)
{
    union { float f; unsigned int u; } v;
    int e, sh;
    unsigned int m;
    int res;

    v.f = f;
    e = (int)((v.u >> 23) & 0xffu) - 127;
    if (e < -16) {
        return 0;
    }
    if (e > 14) {
        e = 14;
    }
    m = (v.u & 0x7fffffu) | 0x800000u;
    sh = e - 7;
    res = sh >= 0 ? (int)(m << sh) : (int)(m >> (-sh));
    return (v.u & 0x80000000u) ? -res : res;
}

static inline int zmot_calc_t_q16(float frame, int k0, int span)
{
    int dt_q16;

    if (zmot_exact()) {
        float dt = frame - (float)k0;

        if (span > 0) {
            float inverse = (float)span;

            inverse = _builtin_fsrra(inverse);
            inverse *= inverse;
            dt *= inverse;
        }
        zmot_t_ex = dt;
        return 0;
    }
    if (__builtin_expect(zstrip_anim_mode() >= 2 || zmot_step_far, 0)) {
        return 0;
    }
    dt_q16 = zmot_float_to_q16(frame) - (k0 << 16);
    if (span <= 1) {
        return dt_q16;
    }
    if (span <= 64) {
        return (int)(((long long)dt_q16 * (int)zmot_inv_span_q16[span]) >> 16);
    }
    return dt_q16 / span;
}

static inline float zmot_calc_t_float(float frame, int k0, int span)
{
    float dt;

    if (zmot_exact()) {
        dt = frame - (float)k0;
        if (span > 0) {
            float inverse = (float)span;

            inverse = _builtin_fsrra(inverse);
            inverse *= inverse;
            dt *= inverse;
        }
        return dt;
    }
    if (__builtin_expect(zstrip_anim_mode() >= 2 || zmot_step_far, 0)) {
        return 0.0f;
    }
    dt = frame - (float)k0;
    if (span <= 1) {
        return dt;
    }
    if (span <= 64) {
        return dt * zmot_inv_span_f[span];
    }
    return dt / (float)span;
}

static inline int zmot_lerp_i32(int a0, int a1, int t_q16)
{
    if (zmot_exact()) {
        float rest = 1.0F - zmot_t_ex;

        return (int)(((float)a0 * rest) + ((float)a1 * zmot_t_ex));
    }
    return a0 + (int)((((long long)a1 - (long long)a0) * t_q16) >> 16);
}

#endif /* SA1Z_ZMOTION_H */
