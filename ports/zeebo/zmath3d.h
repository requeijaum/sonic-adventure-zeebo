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
 * d = n.lo em [-16129..+16129] (+ = de frente para a luz -> indice 0 da paleta DC;
 * - = contra a luz -> indice 255 da paleta DC). Aplica base_rgb * col + specular offset! */
static inline unsigned int zmath_shade_lantern_argb(unsigned int col, const signed char *n,
                                                    const int *lo, const unsigned int *pal,
                                                    const unsigned int *off_pal, int textured)
{
    int d = n[0] * lo[0] + n[1] * lo[1] + n[2] * lo[2];
    int idx = 127 - ((d * 129) >> 14);
    unsigned int base, offs, r, g, b;

    if (idx < 0) idx = 0;
    else if (idx > 255) idx = 255;
    base = pal[idx * 2];
    offs = off_pal[idx * 2];
    if (!textured) {
        r = ((((col >> 16) & 0xffu) * ((base >> 16) & 0xffu)) >> 8) + ((offs >> 16) & 0xffu);
        g = ((((col >> 8)  & 0xffu) * ((base >> 8)  & 0xffu)) >> 8) + ((offs >> 8)  & 0xffu);
        b = ((( col        & 0xffu) * ( base        & 0xffu)) >> 8) + ( offs        & 0xffu);
    } else {
        r = ((((col >> 16) & 0xffu) * ((base >> 16) & 0xffu)) >> 8) + (((offs >> 16) & 0xffu) >> 1);
        g = ((((col >> 8)  & 0xffu) * ((base >> 8)  & 0xffu)) >> 8) + (((offs >> 8)  & 0xffu) >> 1);
        b = ((( col        & 0xffu) * ( base        & 0xffu)) >> 8) + (( offs        & 0xffu) >> 1);
    }
    if (r > 255u) r = 255u;
    if (g > 255u) g = 255u;
    if (b > 255u) b = 255u;
    return (col & 0xff000000u) | (r << 16) | (g << 8) | b;
}

#endif /* SA1Z_ZMATH3D_H */
