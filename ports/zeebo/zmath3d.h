/* zmath3d.h — matematica pura de projecao, profundidade e sombreamento 3D
 * compartilhada entre zlive.c / zstrip.c (ARM, sem FPU) e ninja/selftest.c (host). */
#ifndef SA1Z_ZMATH3D_H
#define SA1Z_ZMATH3D_H

static inline int zmath_fix16(float x)
{
    return (int)(x * 65536.0f);
}

/* matriz de projecao 3D em GL_FIXED 16.16 (colunas):
 * x_clip = sx/320 vx + (cx-320)/320 vz
 * y_clip = -sy/240 vy - (cy-240)/240 vz
 * z_clip = -1, w_clip = vz => z_ndc = -1/vz */
static inline void zmath_build_proj(int *p, float sx, float sy, float cx, float cy)
{
    int i;

    for (i = 0; i < 16; i++) {
        p[i] = 0;
    }
    p[0] = zmath_fix16(sx * (1.0f / 320.0f));
    p[8] = zmath_fix16((cx - 320.0f) * (1.0f / 320.0f));
    p[5] = zmath_fix16(-sy * (1.0f / 240.0f));
    p[9] = zmath_fix16(-(cy - 240.0f) * (1.0f / 240.0f));
    p[14] = -(1 << 16);
    p[11] = 1 << 16;
}

/* chave de ordenacao 1/z de uma esfera translucida:
 * - fora da camera e a frente (vz >= rad > 0): 1/vz do centro;
 * - envolvendo a camera ou centro atras (vz < rad): 1/(vz + rad) da ponta distante
 *   (impede agua/ceu de saltarem para cima da HUD e do menu de pausa);
 * - esfera inteira atras da camera: 0. */
static inline float zmath_sphere_sort_key(float vz, float rad)
{
    if (vz >= rad && vz > 0.001f) {
        return 1.0f / vz;
    }
    {
        float far_z = vz + rad;

        return far_z > 0.001f ? 1.0f / far_z : 0.0f;
    }
}

/* remapeia fz = 1/vz em 16.16 para z_in = 7,5 + 8,5*(1/vz) sob glOrthox(..., -16, 1),
 * produzindo z_ndc = -(2*z_in + 15)/17 = -1/vz (identico a zmath_build_proj) */
static inline int zmath_sprite3d_z_fix(int fz)
{
    if (fz > (1 << 16)) {
        fz = 1 << 16;
    } else if (fz < 0) {
        fz = 0;
    }
    return (15 << 15) + ((fz * 17) >> 1);
}

/* mapeamento esferico de ambiente (NJD_FLAG_USE_ENV) em inteiros 8.8 (1.0 = 256) */
static inline void zmath_env_uv_88(const signed char *n, const int *env_o, int *pu, int *pv)
{
    int eu = 128 + ((n[0] * env_o[0] + n[1] * env_o[1] + n[2] * env_o[2]) >> 8);
    int ev = 128 + ((n[0] * env_o[3] + n[1] * env_o[4] + n[2] * env_o[5]) >> 8);

    *pu = eu < -32768 ? -32768 : (eu > 32767 ? 32767 : eu);
    *pv = ev < -32768 ? -32768 : (ev > 32767 ? 32767 : ev);
}

/* sombreamento difuso em inteiros: 0,70 + 0,30 * max(0, n.l), preservando alfa */
static inline unsigned int zmath_shade_argb(unsigned int col, const signed char *n, const int *lo)
{
    int d = n[0] * lo[0] + n[1] * lo[1] + n[2] * lo[2];
    unsigned int sh;

    d = d < 0 ? 0 : (d > 16384 ? 16384 : d);
    sh = 179u + (((unsigned int)d * 77u) >> 14);
    return (col & 0xff000000u) |
           ((((col >> 16) & 0xffu) * sh >> 8) << 16) |
           ((((col >> 8) & 0xffu) * sh >> 8) << 8) |
           ((col & 0xffu) * sh >> 8);
}

/* Iluminacao original do Dreamcast (Lantern Engine / PL_*.bin em sa1_live_palette):
 * cada entrada idx em [0..255] tem pal[idx*2] = base ARGB e pal[idx*2+1] = offset especular ARGB.
 * d = n.lo em [-16129..+16129] (+ = de frente para a luz -> idx 0; - = contra a luz -> idx 255). */
static inline unsigned int zmath_shade_lantern_argb(unsigned int col, const signed char *n,
                                                    const int *lo, const unsigned int *pal,
                                                    int use_spec, int textured)
{
    int d = n[0] * lo[0] + n[1] * lo[1] + n[2] * lo[2];
    int idx = 127 - ((d * 129) >> 14);
    unsigned int base, offs, r, g, b;

    if (idx < 0) idx = 0;
    else if (idx > 255) idx = 255;
    base = pal[idx * 2];
    offs = use_spec ? pal[idx * 2 + 1] : 0u;
    r = (((col >> 16) & 0xffu) * ((base >> 16) & 0xffu)) >> 8;
    g = (((col >> 8)  & 0xffu) * ((base >> 8)  & 0xffu)) >> 8;
    b = (( col        & 0xffu) * ( base        & 0xffu)) >> 8;
    if (offs != 0u) {
        unsigned int sh = textured ? 1u : 0u;
        r += ((offs >> 16) & 0xffu) >> sh;
        g += ((offs >> 8)  & 0xffu) >> sh;
        b += ( offs        & 0xffu) >> sh;
    }
    if (r > 255u) r = 255u;
    if (g > 255u) g = 255u;
    if (b > 255u) b = 255u;
    return (col & 0xff000000u) | (r << 16) | (g << 8) | b;
}

/* Arredondamento simetrico (sem vies negativo de complemento de dois!) ao multiplo de step > 0 */
static inline int zmath_round_step(int v, int step)
{
    int half;

    if (step <= 1) {
        return v;
    }
    half = step >> 1;
    if (v >= 0) {
        return ((v + half) / step) * step;
    }
    return -(((-v + half) / step) * step);
}

/* Wobble estilo GTE do PS1 sem deslocar o chao e sem cisalhar perspectiva:
 * 1) Terreno estatico (is_land) e malhas gigantes (radius > 60) mantem mdl[0..15] exatos
 *    (zero fendas entre blocos de chao, zero inclinacao de horizonte e pes colados no solo).
 * 2) Modelos locais (ossos de personagens, aneis, inimigos, caixas, folhagem) quantizam
 *    simetricamente o centro em espaco de vista (vx, vy) para a grade de pixels do GTE
 *    (mode 1 = 320x240 1,5px; mode 2 = 160x120 3,0px em 480p) e a base 3x3 em s3.12 / s3.10
 *    re-ancorando mdl[12..14] em torno de model->center para cancelar CamPos 100% exato! */
static inline void zmath_apply_gte_wobble(int *mdl, const float *xm,
                                          float cx, float cy, float cz, float radius,
                                          float proj_sy, int mode, int is_land)
{
    float vx, vy, vz, px_grid;
    int cx_q, cy_q, cz_q, vx_q, vy_q, vz_q, step, rshift, rhalf, rmask, i;

    if (mode <= 0 || is_land || radius > 60.0f || proj_sy <= 1.0f) {
        return;
    }
    vx = xm[0] * cx + xm[4] * cy + xm[8]  * cz + xm[12];
    vy = xm[1] * cx + xm[5] * cy + xm[9]  * cz + xm[13];
    vz = xm[2] * cx + xm[6] * cy + xm[10] * cz + xm[14];
    if (vz <= 0.5f) {
        return;
    }
    px_grid = mode >= 2 ? 3.2f : 1.6f;
    step = zmath_fix16((vz * px_grid) / proj_sy);
    if (step < 16) {
        step = 16;
    }
    vx_q = zmath_round_step(zmath_fix16(vx), step);
    vy_q = zmath_round_step(zmath_fix16(vy), step);
    vz_q = zmath_fix16(vz);

    /* Base 3x3: s3.12 (1/4096, real PS1 GTE) no modo 1; s3.10 (1/1024) no modo 2, simetrico */
    rshift = mode >= 2 ? 6 : 4;
    rhalf = 1 << (rshift - 1);
    rmask = ~((1 << rshift) - 1);
    for (i = 0; i < 11; i++) {
        if ((i & 3) != 3) {
            mdl[i] = (mdl[i] + rhalf) & rmask;
        }
    }

    /* Re-ancora a translacao em model->center: cancela 100% de CamPos / coordenadas grandes! */
    cx_q = zmath_fix16(cx);
    cy_q = zmath_fix16(cy);
    cz_q = zmath_fix16(cz);
    mdl[12] = vx_q - (int)(((long long)mdl[0] * cx_q + (long long)mdl[4] * cy_q + (long long)mdl[8]  * cz_q) >> 16);
    mdl[13] = vy_q - (int)(((long long)mdl[1] * cx_q + (long long)mdl[5] * cy_q + (long long)mdl[9]  * cz_q) >> 16);
    mdl[14] = vz_q - (int)(((long long)mdl[2] * cx_q + (long long)mdl[6] * cy_q + (long long)mdl[10] * cz_q) >> 16);
}

#endif /* SA1Z_ZMATH3D_H */
