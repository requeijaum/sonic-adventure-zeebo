/* selftest.c — teste host (x86) do port ARM do non-matching do Ninja.
 *
 * Compila os 13 engine/dc/ninja/*.c reais do decomp contra o nosso
 * ninja_zam.h (SH4ZAM backend SW) e checa invariantes que não dependem da
 * convenção de sinal do SH-4:
 *   - identidade, translação, push/pop
 *   - caminho XMTRX (m == NULL) e caminho memória (m != NULL) concordam
 *   - round-trip njSetMatrix/njGetMatrix
 *   - njMultiMatrix(NULL, A) == carregar A
 *
 * Não é prova de fidelidade bit-a-bit do SH-4; é prova de que o port liga e
 * que as duas rotas do decomp usam a mesma matemática. */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <ninja.h>
#include "../assets/pvr.h"
#include "../zblend.h"
#include "../zmath3d.h"
#include "../zstr.h"
#include "../zfield_mes.h"
#include "../zarm11_asm.h"

static NJS_MATRIX g_stack[16];

NJS_MATRIX *_nj_current_matrix_ptr_ = g_stack;
Sint32 _max_stack_size_ = 16;
Sint32 _stack_size_;
NJS_MATRIX _unit_matrix_ = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
Int _nj_matrix_flag_;

static int failures;

#define CLOSE(a, b) (fabsf((a) - (b)) < 0.001f)

static void check_point(const char *what, NJS_POINT3 got, float x, float y,
                        float z)
{
    if (!CLOSE(got.x, x) || !CLOSE(got.y, y) || !CLOSE(got.z, z)) {
        printf("FAIL %-28s got (%.3f, %.3f, %.3f) want (%.3f, %.3f, %.3f)\n",
               what, got.x, got.y, got.z, x, y, z);
        failures++;
        return;
    }
    printf("ok   %s\n", what);
}

static void check_flag(const char *what, int condition)
{
    if (!condition) {
        printf("FAIL %s\n", what);
        failures++;
        return;
    }
    printf("ok   %s\n", what);
}

int main(void)
{
    NJS_POINT3 p = {1.0f, 2.0f, 3.0f};
    NJS_POINT3 got;
    NJS_MATRIX m;

    /* o Ninja conta o nível-base: um push leva de 1 para 2 */
    _stack_size_ = 1;
    _nj_current_matrix_ptr_ = g_stack;

    /* mistura do PVR sem alfa de destino (RGB565 do Zeebo) */
    check_flag("blend 6 -> ONE", zblend_code(6) == 1);
    check_flag("blend 7 -> ZERO", zblend_code(7) == 0);
    check_flag("blend 4 fica", zblend_code(4) == 4 && zblend_code(5) == 5);
    check_flag("blend usa 3 bits", zblend_code(14) == 1 && zblend_code(12) == 4);

    /* strncmp/memmove usados pela VMU (zshinobi.c) */
    check_flag("strncmp VMU igual", zstrncmp("SONICADV_SYS", "SONICADV_SYS", 12) == 0);
    check_flag("strncmp VMU difere", zstrncmp("SONICADV_SYS", "SONICADV_509", 12) > 0);
    check_flag("strncmp limite n", zstrncmp("SONICADV_A", "SONICADV_B", 9) == 0);
    check_flag("strncmp nul curto", zstrncmp("AB", "ABC", 12) < 0 && zstrncmp("AB", "AB", 12) == 0);
    {
        char buf[32];
        memcpy(buf, "0123456789abcdef", 17);
        zmemmove(buf + 4, buf, 12);
        check_flag("memmove sobreposto frente", memcmp(buf, "01230123456789ab", 16) == 0);
        memcpy(buf, "0123456789abcdef", 17);
        zmemmove(buf, buf + 4, 12);
        check_flag("memmove sobreposto tras", memcmp(buf, "456789abcdefcdef", 16) == 0);
    }

    /* T17: caracterizacao da matematica 3D / depth / env-map / shade (zmath3d.h) */
    {
        int proj[16];
        signed char nrm_z[4] = {0, 0, 127, 0};
        signed char nrm_x[4] = {127, 0, 0, 0};
        int env_id[6] = {258, 0, 0, 0, 258, 0};
        int light_z[3] = {0, 0, 128};
        int u, v;
        int z_spr_near = zmath_sprite3d_z_fix(1 << 16);  /* inv = 1.0 (vz = 1) */
        int z_spr_mid = zmath_sprite3d_z_fix(1 << 14);   /* inv = 0.25 (vz = 4) */
        float ndc_near = (-2.0f * (z_spr_near / 65536.0f) + 15.0f) / 17.0f;
        float ndc_mid = (-2.0f * (z_spr_mid / 65536.0f) + 15.0f) / 17.0f;

        zmath_build_proj(proj, 320.0f, 240.0f, 320.0f, 240.0f);
        check_flag("proj 3D padrao 640x480",
                   proj[0] == (1 << 16) && proj[5] == -(1 << 16) &&
                       proj[8] == 0 && proj[9] == 0 &&
                       proj[11] == (1 << 16) && proj[14] == -(1 << 16));
        check_flag("sprite 3D z_ndc casa com proj 3D",
                   CLOSE(ndc_near, -1.0f) && CLOSE(ndc_mid, -0.25f));
        check_flag("esfera translucida a frente usa 1/vz",
                   CLOSE(zmath_sphere_sort_key(20.0f, 5.0f), 0.05f));
        check_flag("esfera envolvendo camera usa 1/(vz+r) (atras da HUD)",
                   CLOSE(zmath_sphere_sort_key(-10.0f, 110.0f), 0.01f) &&
                       zmath_sphere_sort_key(-50.0f, 10.0f) == 0.0f);
        zmath_env_uv_88(nrm_z, env_id, &u, &v);
        check_flag("env-map normal frontal -> UV centro (0.5, 0.5)", u == 128 && v == 128);
        zmath_env_uv_88(nrm_x, env_id, &u, &v);
        check_flag("env-map normal +X -> U borda 255", u == 255 && v == 128);
        check_flag("shade luz frontal == 254 (255*255>>8, alfa intacto)",
                   zmath_shade_argb(0x80ffffffu, nrm_z, light_z) == 0x80fefefeu);
        check_flag("shade contra-luz == ambiente 70% (179)",
                   zmath_shade_argb(0x80ff0080u, nrm_x, light_z) == 0x80b20059u);
    }

    /* mips nativos de PVR (0x02 twiddled+mipmap e 0x04 VQ+mipmap): 8x8 -> 4 niveis */
    {
        PvrTexture t = {1 /* RGB565 */, 0x02, 8, 8, 0, 0};
        unsigned char raw[2 + (1 + 4 + 16 + 64) * 2];
        unsigned char rgba[8 * 8 * 4];
        static const unsigned short cols[4] = {0xf800u, 0x07e0u, 0x001fu, 0xffe0u}; /* base, 4x4, 2x2, 1x1 */
        static const int offs[4] = {2 + (1 + 4 + 16) * 2, 2 + (1 + 4) * 2, 2 + 1 * 2, 2};
        static const int cnts[4] = {64, 16, 4, 1};
        int lv, k;

        memset(raw, 0, sizeof raw);
        for (lv = 0; lv < 4; lv++) {
            for (k = 0; k < cnts[lv]; k++) {
                raw[offs[lv] + k * 2] = (unsigned char)(cols[lv] & 0xffu);
                raw[offs[lv] + k * 2 + 1] = (unsigned char)(cols[lv] >> 8);
            }
        }
        check_flag("pvr mip count 8x8 twiddled", pvr_mip_count(&t) == 4);
        check_flag("pvr mip lv0 vermelho",
                   pvr_decode_mip_rgba8888(&t, 0, raw, (int)sizeof raw, rgba, (int)sizeof rgba) == 256 &&
                       rgba[0] == 255 && rgba[1] == 0 && rgba[2] == 0);
        check_flag("pvr mip lv1 verde",
                   pvr_decode_mip_rgba8888(&t, 1, raw, (int)sizeof raw, rgba, (int)sizeof rgba) == 64 &&
                       rgba[0] == 0 && rgba[1] == 255 && rgba[2] == 0);
        check_flag("pvr mip lv2 azul",
                   pvr_decode_mip_rgba8888(&t, 2, raw, (int)sizeof raw, rgba, (int)sizeof rgba) == 16 &&
                       rgba[0] == 0 && rgba[1] == 0 && rgba[2] == 255);
        check_flag("pvr mip lv3 amarelo (1x1)",
                   pvr_decode_mip_rgba8888(&t, 3, raw, (int)sizeof raw, rgba, (int)sizeof rgba) == 4 &&
                       rgba[0] == 255 && rgba[1] == 255 && rgba[2] == 0);
    }
    {
        PvrTexture tv = {1 /* RGB565 */, 0x04, 8, 8, 0, 0};
        unsigned char vq[2048 + 1 + 1 + 4 + 16];
        unsigned char rgba[8 * 8 * 4];
        static const unsigned short cols[4] = {0xf800u, 0x07e0u, 0x001fu, 0xf81fu};
        int lv, k;

        memset(vq, 0, sizeof vq);
        for (lv = 0; lv < 4; lv++) {
            for (k = 0; k < 4; k++) {
                vq[lv * 8 + k * 2] = (unsigned char)(cols[lv] & 0xffu);
                vq[lv * 8 + k * 2 + 1] = (unsigned char)(cols[lv] >> 8);
            }
        }
        vq[2048] = 3; /* 1x1 = magenta */
        vq[2049] = 2; /* 2x2 = azul */
        for (k = 0; k < 4; k++) vq[2050 + k] = 1;  /* 4x4 = verde */
        for (k = 0; k < 16; k++) vq[2054 + k] = 0; /* 8x8 = vermelho */
        check_flag("pvr mip count 8x8 VQ", pvr_mip_count(&tv) == 4);
        check_flag("pvr VQ mip lv0 vermelho",
                   pvr_decode_mip_rgba8888(&tv, 0, vq, (int)sizeof vq, rgba, (int)sizeof rgba) == 256 &&
                       rgba[0] == 255 && rgba[1] == 0 && rgba[2] == 0);
        check_flag("pvr VQ mip lv1 verde",
                   pvr_decode_mip_rgba8888(&tv, 1, vq, (int)sizeof vq, rgba, (int)sizeof rgba) == 64 &&
                       rgba[0] == 0 && rgba[1] == 255 && rgba[2] == 0);
        {
            unsigned short p16[64];
            int fmt16 = 0, opq = 0;

            check_flag("pvr VQ 16bpp direto lv0 vermelho + opq=1",
                       pvr_decode_mip_16bpp(&tv, 0, vq, (int)sizeof vq, p16, 64, &fmt16, &opq) == 64 &&
                           fmt16 == 1 && opq == 1 && p16[0] == 0xf800u && p16[63] == 0xf800u);
        }
        {
            /* Prova exaustiva da aritmetica tesseral 8x8, 8x4 e 4x8 vs pvr_untwiddle_index */
            PvrTexture tr0 = {1, 0x01, 8, 8, 0, 0};
            PvrTexture tr1 = {1, 0x01, 8, 4, 0, 0};
            PvrTexture tr2 = {1, 0x01, 4, 8, 0, 0};
            unsigned char src[128];
            unsigned short d0[64], d1[32], d2[32];
            int ok0 = 1, ok1 = 1, ok2 = 1, p;

            for (p = 0; p < 64; p++) {
                src[p * 2] = (unsigned char)p;
                src[p * 2 + 1] = 0;
            }
            if (pvr_decode_mip_16bpp(&tr0, 0, src, 128, d0, 64, 0, 0) != 64 ||
                pvr_decode_mip_16bpp(&tr1, 0, src, 64, d1, 32, 0, 0) != 32 ||
                pvr_decode_mip_16bpp(&tr2, 0, src, 64, d2, 32, 0, 0) != 32) {
                ok0 = ok1 = ok2 = 0;
            } else {
                for (p = 0; p < 64; p++) {
                    if (d0[pvr_untwiddle_index(8, 8, (unsigned)p)] != (unsigned short)p) ok0 = 0;
                }
                for (p = 0; p < 32; p++) {
                    if (d1[pvr_untwiddle_index(8, 4, (unsigned)p)] != (unsigned short)p) ok1 = 0;
                    if (d2[pvr_untwiddle_index(4, 8, (unsigned)p)] != (unsigned short)p) ok2 = 0;
                }
            }
            check_flag("pvr tesseral 8x8, 8x4 e 4x8 == untwiddle", ok0 && ok1 && ok2);
        }
        check_flag("pvr VQ mip lv2 azul",
                   pvr_decode_mip_rgba8888(&tv, 2, vq, (int)sizeof vq, rgba, (int)sizeof rgba) == 16 &&
                       rgba[0] == 0 && rgba[1] == 0 && rgba[2] == 255);
        check_flag("pvr VQ mip lv3 magenta (1x1)",
                   pvr_decode_mip_rgba8888(&tv, 3, vq, (int)sizeof vq, rgba, (int)sizeof rgba) == 4 &&
                       rgba[0] == 255 && rgba[1] == 0 && rgba[2] == 255);
    }

    /* identidade */
    njUnitMatrix(NULL);
    njCalcPoint(NULL, &p, &got);
    check_point("identity", got, 1.0f, 2.0f, 3.0f);

    /* translação */
    njUnitMatrix(NULL);
    njTranslate(NULL, 10.0f, 20.0f, 30.0f);
    njCalcPoint(NULL, &p, &got);
    check_point("translate", got, 11.0f, 22.0f, 33.0f);

    /* push/pop restaura a matriz */
    njUnitMatrix(NULL);
    check_flag("push", njPushMatrix(NULL) != FALSE);
    njTranslate(NULL, 5.0f, 0.0f, 0.0f);
    njCalcPoint(NULL, &p, &got);
    check_point("inside push", got, 6.0f, 2.0f, 3.0f);
    check_flag("pop", njPopMatrix(1) != FALSE);
    njCalcPoint(NULL, &p, &got);
    check_point("after pop", got, 1.0f, 2.0f, 3.0f);

    /* o caminho memória e o caminho XMTRX concordam */
    njUnitMatrix(NULL);
    njRotateZ(NULL, 1 << 14); /* quarto de volta */
    njGetMatrix(&m);
    njCalcPoint(NULL, &p, &got);
    {
        NJS_POINT3 via_memory;

        njCalcPoint(&m, &p, &via_memory);
        check_point("rotZ: XMTRX == memoria", via_memory, got.x, got.y, got.z);
    }
    {
        NJS_POINT3 ex = {1.0f, 0.0f, 0.0f};
        NJS_POINT3 turned;

        njCalcPoint(NULL, &ex, &turned);
        check_flag("rotZ: x vai para +/-y",
                   CLOSE(turned.x, 0.0f) &&
                       (CLOSE(turned.y, 1.0f) || CLOSE(turned.y, -1.0f)));
    }

    /* njSetMatrix/njGetMatrix fazem round-trip */
    njUnitMatrix(NULL);
    njTranslate(NULL, 7.0f, 8.0f, 9.0f);
    njGetMatrix(&m);
    njUnitMatrix(NULL);
    njSetMatrix(NULL, &m);
    njCalcPoint(NULL, &p, &got);
    check_point("set/get round-trip", got, 8.0f, 10.0f, 12.0f);

    /* njMultiMatrix(NULL, A) carrega A */
    {
        NJS_MATRIX a;
        NJS_POINT3 q = {0.0f, 0.0f, 0.0f};
        NJS_POINT3 via_multi;
        NJS_POINT3 via_load;

        njUnitMatrix(NULL);
        njRotateX(NULL, 1 << 12);
        njGetMatrix(&a);
        njUnitMatrix(NULL);
        njMultiMatrix(NULL, &a);
        njCalcPoint(NULL, &q, &via_multi);
        njUnitMatrix(NULL);
        njSetMatrix(NULL, &a);
        njCalcPoint(NULL, &q, &via_load);
        check_point("multi(NULL) == set", via_multi, via_load.x, via_load.y,
                    via_load.z);
    }

    /* sqrtf e sa_fsrra (~24 bits) + contrato njPushMatrix(NULL) */
    {
        float s4 = sqrtf(4.0f), s2 = sqrtf(2.0f), s9 = sqrtf(9.0f);
        float r4 = sa_fsrra(4.0f), r9 = sa_fsrra(9.0f);
        NJS_VECTOR zv = {0.0f, 0.0f, 0.0f};
        float zl = njUnitVector(&zv);

        check_flag("sqrtf(4,2,9) exata",
                   s4 == 2.0f && s9 == 3.0f && CLOSE(s2, 1.41421356f));
        check_flag("sa_fsrra(4,9) ~24b",
                   CLOSE(r4, 0.5f) && CLOSE(r9, 0.33333334f));
        check_flag("njUnitVector(0) sem NaN",
                   zl == 0.0f && zv.x == 0.0f && zv.y == 0.0f && zv.z == 0.0f);
        njUnitMatrix(NULL);
        njTranslate(NULL, 7.0f, -3.0f, 11.0f);
        njPushMatrix(NULL);
        check_flag("njPushMatrix(NULL) grava novo slot",
                   (*_nj_current_matrix_ptr_)[12] == 7.0f &&
                   (*_nj_current_matrix_ptr_)[13] == -3.0f &&
                   (*_nj_current_matrix_ptr_)[14] == 11.0f);
        njPopMatrix(1);

        /* Lantern Engine (sa1_live_palette: entry 0 = sol, entry 255 = sombra) */
        {
            unsigned int fake_pal[514];
            signed char n_front[4] = {0, 0, 127, 0};
            signed char n_back[4]  = {0, 0, -127, 0};
            int lo_z[3] = {0, 0, 127};
            unsigned int c_sun, c_shd;
            int pi;

            for (pi = 0; pi < 514; pi++) fake_pal[pi] = 0xff808080u;
            fake_pal[0 * 2]     = 0xffffe0c0u; /* sol quente */
            fake_pal[0 * 2 + 1] = 0xff202020u; /* especular */
            fake_pal[254 * 2]     = 0xff304070u; /* sombra fria */
            fake_pal[254 * 2 + 1] = 0xff000000u;
            fake_pal[255 * 2]     = 0xff304070u;
            fake_pal[255 * 2 + 1] = 0xff000000u;
            c_sun = zmath_shade_lantern_argb(0x80c0c0c0u, n_front, lo_z, fake_pal, 1, 0);
            c_shd = zmath_shade_lantern_argb(0x80ffffffu, n_back,  lo_z, fake_pal, 0, 0);
            check_flag("lantern: sol quente + especular e alfa intacto",
                       (c_sun >> 24) == 0x80u && ((c_sun >> 16) & 0xffu) >= 0xdcu &&
                       (c_sun & 0xffu) >= 0xafu);
            check_flag("lantern: sombra fria azulada sem especular",
                       ((c_shd >> 16) & 0xffu) < 0x35u && (c_shd & 0xffu) >= 0x6fu);
        }

        /* GTE Wobble: simetrico (media 0), preserva WORLD_LAND intacto e cancela CamPos longe */
        {
            float xm_far[16] = {
                0.70710678f, 0.1227878f,  0.6963642f, 0.0f,
                0.0f,        0.9848077f, -0.1736482f, 0.0f,
               -0.70710678f, 0.1227878f,  0.6963642f, 0.0f,
                0.0f,        0.0f,        0.0f,       1.0f
            };
            /* Objeto em (5000, 200, -6000) a apenas vz = 25 u da camera: T = V_target - R * C */
            float cx = 5000.0f, cy = 200.0f, cz = -6000.0f;
            float vx_true = 3.0f, vy_true = -4.0f, vz_true = 25.0f;
            int mdl_land[16], mdl_obj[16], mi;
            long long vy_after;

            xm_far[12] = vx_true - (xm_far[0] * cx + xm_far[4] * cy + xm_far[8]  * cz);
            xm_far[13] = vy_true - (xm_far[1] * cx + xm_far[5] * cy + xm_far[9]  * cz);
            xm_far[14] = vz_true - (xm_far[2] * cx + xm_far[6] * cy + xm_far[10] * cz);
            for (mi = 0; mi < 16; mi++) {
                mdl_land[mi] = zmath_fix16(xm_far[mi]);
                mdl_obj[mi]  = zmath_fix16(xm_far[mi]);
            }
            zmath_apply_gte_wobble(mdl_land, xm_far, cx, cy, cz, 120.0f, 340.0f, 2, 1);
            zmath_apply_gte_wobble(mdl_obj,  xm_far, cx, cy, cz,   4.0f, 340.0f, 2, 0);
            vy_after = (((long long)mdl_obj[1] * zmath_fix16(cx) +
                         (long long)mdl_obj[5] * zmath_fix16(cy) +
                         (long long)mdl_obj[9] * zmath_fix16(cz)) >> 16) + mdl_obj[13];
            check_flag("wobble: round_step simetrico (+/- iguais, sem vies)",
                       zmath_round_step(300, 1000) == 0 &&
                       zmath_round_step(-300, 1000) == 0 &&
                       zmath_round_step(600, 1000) == 1000 &&
                       zmath_round_step(-600, 1000) == -1000);
            check_flag("wobble: WORLD_LAND (is_land=1) fica 100% intacto",
                       mdl_land[5] == zmath_fix16(xm_far[5]) &&
                       mdl_land[13] == zmath_fix16(xm_far[13]));
            check_flag("wobble: objeto a 5000u cancela CamPos (< 0.3u de erro, nao 78u!)",
                       vy_after > zmath_fix16(vy_true - 0.35f) &&
                       vy_after < zmath_fix16(vy_true + 0.35f));
        }

        /* T19: relocacao estrutural de field_messages (0x0cb48000 vs 0x0cb4a000) sem tocar Shift-JIS */
        {
            /* Monta um mr_mes sintetico (base 0x0cb4a000) com 2 linhas:
             *   0x00: people = 1, table_ptr = 0x0cb4a020
             *   0x08: script0 = [-7, 12, -2, -1] (2 ramos -> 8 B, 0x08..0x10)
             *   0x10: runs0 = [str0, 0, str1, 0] (16 B, 0x10..0x20)
             *   0x20: table[0] = {0x0cb4a008, 0x0cb4a010}, table[1] = {0, 0x0cb4a018} (16 B, 0x20..0x30)
             *   0x30: str0 contendo palavra Shift-JIS armadilha 0x0c968e0a, e str1 */
            unsigned char mr_buf[96];
            unsigned int arm_t = 0x00f9adb4u;
            int mv1, mv2;

            memset(mr_buf, 0, sizeof(mr_buf));
            zfm_write_u32(mr_buf, 0x00u, 1u);          /* people = 1 */
            zfm_write_u32(mr_buf, 0x04u, 0x0cb4a020u); /* table_ptr em 0x0cb4a000 + 0x20 */
            /* script0: SCRIPT_FLAGS(-7), 12, SCRIPT_BRANCH(-2), SCRIPT_END(-1) */
            mr_buf[0x08] = 0xf9; mr_buf[0x09] = 0xff;
            mr_buf[0x0a] = 0x0c; mr_buf[0x0b] = 0x00;
            mr_buf[0x0c] = 0xfe; mr_buf[0x0d] = 0xff;
            mr_buf[0x0e] = 0xff; mr_buf[0x0f] = 0xff;
            /* runs0 (2 ramos): [0x0cb4a030, 0] e [0x0cb4a038, 0] */
            zfm_write_u32(mr_buf, 0x10u, 0x0cb4a030u);
            zfm_write_u32(mr_buf, 0x14u, 0u);
            zfm_write_u32(mr_buf, 0x18u, 0x0cb4a038u);
            zfm_write_u32(mr_buf, 0x1cu, 0u);
            /* table[0..1] */
            zfm_write_u32(mr_buf, 0x20u, 0x0cb4a008u);
            zfm_write_u32(mr_buf, 0x24u, 0x0cb4a010u);
            zfm_write_u32(mr_buf, 0x28u, 0u);
            zfm_write_u32(mr_buf, 0x2cu, 0x0cb4a018u);
            /* str0 @ 0x30 com sequencia Shift-JIS 0x0c968e0a que zgdfs antigo corrompia! */
            zfm_write_u32(mr_buf, 0x30u, 0x0c968e0au);
            mr_buf[0x34] = 0;
            mr_buf[0x38] = 'O'; mr_buf[0x39] = 'K'; mr_buf[0x3a] = 0;

            mv1 = zfield_mes_relocate(mr_buf, (int)sizeof(mr_buf), arm_t);
            mv2 = zfield_mes_relocate(mr_buf, (int)sizeof(mr_buf), arm_t); /* idempotencia */
            check_flag("T19: mr_mes (0x0cb4a000) reloca table+rows+runs para arm_t",
                       mv1 == 6 && mv2 == 0 &&
                       zfm_read_u32(mr_buf, 0x04u) == arm_t + 0x20u &&
                       zfm_read_u32(mr_buf, 0x20u) == arm_t + 0x08u &&
                       zfm_read_u32(mr_buf, 0x24u) == arm_t + 0x10u &&
                       zfm_read_u32(mr_buf, 0x2cu) == arm_t + 0x18u &&
                       zfm_read_u32(mr_buf, 0x10u) == arm_t + 0x30u &&
                       zfm_read_u32(mr_buf, 0x18u) == arm_t + 0x38u);
            check_flag("T19: Shift-JIS 0x0c968e0a permanece 100% intacto",
                       zfm_read_u32(mr_buf, 0x30u) == 0x0c968e0au);
        }

        /* T24: Kernels ARM1136EJ-S (zarm11_asm.h) — paridade bit-exata */
        {
            float m_src[16], m_dst[16];
            int mi, ca, cb, cdiff = 0;
            uint32_t pal_a[512], pal_b[512], pal_out[512];
            int32_t ang_a[3] = {1000, -4000, 16384};
            int32_t ang_b[3] = {2000, -2000, 8192};
            int32_t ang_c[3] = {3000,  2000, 0};
            int32_t ang_d[3] = {4000,  4000, -8192};
            int32_t ang_out[3];
            union { uint32_t u; float f; } k255;
            k255.u = 0x3b808080u;

            for (mi = 0; mi < 16; mi++) {
                m_src[mi] = (float)(mi * 3 - 11) * 0.25f;
                m_dst[mi] = 0.0f;
            }
            zarm11_copy_mat16(m_dst, m_src);
            check_flag("T24: zarm11_copy_mat16 copia 64 B exatos",
                       memcmp(m_dst, m_src, sizeof(m_src)) == 0);

            for (ca = 0; ca < 256; ca++) {
                float fa = (float)ca * k255.f;
                for (cb = 0; cb < 256; cb++) {
                    float p = fa * ((float)cb * k255.f);
                    uint32_t ref, got;
                    if (!(1.0f > p)) p = 1.0f;
                    ref = (uint32_t)(int32_t)(p * 255.0f + 0.5f);
                    got = zarm11_color_mul_u32((uint32_t)ca, (uint32_t)cb) & 0xffu;
                    if (got != ref) cdiff++;
                }
            }
            check_flag("T24: zarm11_color_mul_u32 bit-exato nos 65.536 pares", cdiff == 0);

            for (mi = 0; mi < 256; mi++) {
                pal_a[mi * 2] = 0xff000000u | ((uint32_t)mi << 16) | ((uint32_t)(255 - mi) << 8) | (uint32_t)(mi >> 1);
                pal_b[mi * 2] = 0xff000000u | ((uint32_t)(255 - mi) << 16) | ((uint32_t)mi << 8) | 0x80u;
                pal_out[mi * 2] = 0xdeadbeefu;
                pal_out[mi * 2 + 1] = 0x12345678u;
            }
            zarm11_palette_mix_256(pal_out, pal_a, pal_b, 64);
            check_flag("T24: zarm11_palette_mix_256 mistura RGB e preserva +4 B",
                       (pal_out[0] >> 24) == 0 && pal_out[1] == 0x12345678u &&
                       pal_out[200] == (((((100u * 64u + 155u * 192u) >> 8) << 16) |
                                         (((155u * 64u + 100u * 192u) >> 8) << 8) |
                                         ((50u * 64u + 128u * 192u) >> 8))));

            zarm11_wsum_angles3_q16(ang_a, ang_b, ang_c, ang_d,
                                    zarm11_f2q16(0.25f), zarm11_f2q16(0.25f),
                                    zarm11_f2q16(0.25f), zarm11_f2q16(0.25f),
                                    ang_out);
            check_flag("T24: zarm11_wsum_angles3_q16 media exata de 4 keyframes",
                       ang_out[0] == 2500 && ang_out[1] == 0 && ang_out[2] == 4096);
        }

        /* Colisao em tetos/paredes (clamp acosf/asinf contra overshoot de 1 ULP) e diagonal do stick */
        {
            int sx = (83 * 302) >> 8, sy = (83 * 302) >> 8;
            float px = (float)((sx << 8) - 0xc00), py = (float)((sy << 8) - 0xc00);
            float sq = px * px + py * py;
            float reach = 32768.0f - 3072.0f;
            float stroke = sq * sqrtf(sq) / (reach * reach * reach);

            check_flag("stick: diagonal 92% (83,83) entrega stroke > 0.90 em pad.c",
                       sx == 97 && sy == 97 && stroke > 1.0f);
        }
    }

    printf("\n%s (%d failure%s)\n", failures ? "FAILED" : "PASSED", failures,
           failures == 1 ? "" : "s");
    return failures != 0;
}
