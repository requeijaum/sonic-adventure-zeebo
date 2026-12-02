/* ztexture.c — as texturas da Kamui que o Ninja do jogo cria, no GLES1.
 *
 * O Ninja (sdk/ninja/njTexLoad.c, njTexinner.c) descreve cada textura numa
 * KMSURFACEDESC, pede a superfície com kmCreateTextureSurface (tamanho e o
 * tipo do PVR: formato de cor no byte baixo, organização no seguinte) e manda
 * os pixels com kmLoadTexture. Aqui a superfície guarda o índice da textura
 * GL (zstrip) em pSurface, mais um (0 é "sem textura"). njkm_zeebo.c lê esse
 * índice quando o jogo seleciona a textura (njSetkmTextureNumG).
 *
 * Decodifica com assets/pvr.c (twiddled, retângulo, VQ; paleta não). */
#include <AEEStdLib.h>

#include "assets/pvr.h"
#include "zstrip.h"

void zlog(const char *what, const char *name, int value);

/* o layout de KMSURFACEDESC (sdk/include/kamui.h) e de NJS_TEXSURFACE */
struct surface {
    uint32 type;
    uint32 bit_depth;
    uint32 pixel_format;
    uint32 width;
    uint32 height;
    uint32 size;
    uint32 flags;
    uint32 surface; /* índice GL + 1 */
    uint32 virt;
    uint32 phys;
};

/* tipo do PVR: formato de cor e organização (KM_TEXTURE_*) */
int kmCreateTextureSurface(struct surface *s, int width, int height,
                           unsigned int type)
{
    if (s == 0) {
        return -1;
    }
    s->type = type;
    s->pixel_format = type & 0xffu;
    s->width = (uint32)width;
    s->height = (uint32)height;
    /* TextureSize: o Ninja le daqui para decidir se manda os pixels (e em que
     * tamanho). cota superior de qualquer formato nao paletizado (mipmap
     * incluso); o total real vem do arquivo */
    s->size = (uint32)width * (uint32)height * 4u + 4096u;
    s->surface = 0;
    return 0;
}

/* O RGB dos texels transparentes das texturas de recorte (as folhas das
 * palmeiras) é lixo colorido (azul). O PVR não deixa isso vazar, mas o GL
 * filtra RGBA sem pré-multiplicar e a borda das folhas ficava ciano. Aqui
 * os texels quase transparentes herdam a cor dos vizinhos opacos (até 3
 * passos), sem mexer no alfa. */
static void alpha_bleed(unsigned char *p, int w, int h)
{
    unsigned char *ok, *nx;
    int i, x, y, pass, any_t = 0, any_o = 0;

    for (i = 0; i < w * h; i++) {
        if (p[i * 4 + 3] < 128) {
            any_t = 1;
        } else {
            any_o = 1;
        }
    }
    if (!any_t || !any_o) {
        return;
    }
    ok = (unsigned char *)MALLOC((uint32)(w * h * 2));
    if (ok == 0) {
        return;
    }
    nx = ok + w * h;
    for (i = 0; i < w * h; i++) {
        ok[i] = p[i * 4 + 3] >= 128;
    }
    for (pass = 0; pass < 3; pass++) {
        for (i = 0; i < w * h; i++) {
            nx[i] = ok[i];
        }
        for (y = 0; y < h; y++) {
            for (x = 0; x < w; x++) {
                int dx, dy, n = 0, r = 0, g = 0, b = 0;

                if (ok[y * w + x]) {
                    continue;
                }
                for (dy = -1; dy <= 1; dy++) {
                    for (dx = -1; dx <= 1; dx++) {
                        int xx = x + dx, yy = y + dy;

                        if (xx < 0 || yy < 0 || xx >= w || yy >= h ||
                            !ok[yy * w + xx]) {
                            continue;
                        }
                        r += p[(yy * w + xx) * 4];
                        g += p[(yy * w + xx) * 4 + 1];
                        b += p[(yy * w + xx) * 4 + 2];
                        n++;
                    }
                }
                if (n > 0) {
                    p[(y * w + x) * 4] = (unsigned char)(r / n);
                    p[(y * w + x) * 4 + 1] = (unsigned char)(g / n);
                    p[(y * w + x) * 4 + 2] = (unsigned char)(b / n);
                    nx[y * w + x] = 1;
                }
            }
        }
        for (i = 0; i < w * h; i++) {
            ok[i] = nx[i];
        }
    }
    FREE(ok);
}

/* Fallback in-place de filtro de caixa 2x2 caso um nivel menor da cadeia falhe ao decodificar:
 * garante que uma textura criada com GL_LINEAR_MIPMAP_NEAREST receba todos os niveis ate 1x1
 * (textura incompleta fica branca no OpenGL ES 1.0). */
static void box_downsample_2x2(unsigned char *rgba, int mw, int mh)
{
    int x, y, c, pw = mw * 2;

    for (y = 0; y < mh; y++) {
        for (x = 0; x < mw; x++) {
            const unsigned char *p00 = rgba + ((y * 2) * pw + (x * 2)) * 4;
            const unsigned char *p10 = p00 + 4;
            const unsigned char *p01 = p00 + pw * 4;
            const unsigned char *p11 = p01 + 4;
            unsigned char *dst = rgba + (y * mw + x) * 4;

            for (c = 0; c < 4; c++) {
                dst[c] = (unsigned char)(((unsigned int)p00[c] + p10[c] + p01[c] + p11[c] + 2u) >> 2);
            }
        }
    }
}

/* P1: alpha_bleed e downsample direto em 16 bpp (RGBA5551 fmt=2 / RGBA4444 fmt=3),
 * poupando 50% de RAM e eliminando expansao/recompactacao RGBA8888 nos loads. */
static void alpha_bleed16(unsigned short *p, int w, int h, int fmt16)
{
    unsigned char *ok, *nx;
    int i, x, y, pass, any_t = 0, any_o = 0;

    if (fmt16 < 2 || w <= 0 || h <= 0) {
        return;
    }
    for (i = 0; i < w * h; i++) {
        unsigned int a = (fmt16 == 2) ? (p[i] & 1u) : ((p[i] & 0x0fu) >= 8u);
        if (!a) any_t = 1;
        else any_o = 1;
    }
    if (!any_t || !any_o) {
        return;
    }
    ok = (unsigned char *)MALLOC((uint32)(w * h * 2));
    if (ok == 0) {
        return;
    }
    nx = ok + w * h;
    for (i = 0; i < w * h; i++) {
        ok[i] = (unsigned char)((fmt16 == 2) ? (p[i] & 1u) : ((p[i] & 0x0fu) >= 8u));
    }
    for (pass = 0; pass < 3; pass++) {
        for (i = 0; i < w * h; i++) {
            nx[i] = ok[i];
        }
        for (y = 0; y < h; y++) {
            for (x = 0; x < w; x++) {
                int dx, dy, n = 0, r = 0, g = 0, b = 0;

                if (ok[y * w + x]) {
                    continue;
                }
                for (dy = -1; dy <= 1; dy++) {
                    for (dx = -1; dx <= 1; dx++) {
                        int xx = x + dx, yy = y + dy;
                        unsigned short v;

                        if (xx < 0 || yy < 0 || xx >= w || yy >= h || !ok[yy * w + xx]) {
                            continue;
                        }
                        v = p[yy * w + xx];
                        if (fmt16 == 2) {
                            r += (v >> 11) & 0x1f;
                            g += (v >> 6) & 0x1f;
                            b += (v >> 1) & 0x1f;
                        } else {
                            r += (v >> 12) & 0x0f;
                            g += (v >> 8) & 0x0f;
                            b += (v >> 4) & 0x0f;
                        }
                        n++;
                    }
                }
                if (n > 0) {
                    unsigned short cur = p[y * w + x];
                    if (fmt16 == 2) {
                        p[y * w + x] = (unsigned short)((((r / n) & 0x1f) << 11) |
                                                        (((g / n) & 0x1f) << 6) |
                                                        (((b / n) & 0x1f) << 1) |
                                                        (cur & 1u));
                    } else {
                        p[y * w + x] = (unsigned short)((((r / n) & 0x0f) << 12) |
                                                        (((g / n) & 0x0f) << 8) |
                                                        (((b / n) & 0x0f) << 4) |
                                                        (cur & 0x0fu));
                    }
                    nx[y * w + x] = 1;
                }
            }
        }
        for (i = 0; i < w * h; i++) {
            ok[i] = nx[i];
        }
    }
    FREE(ok);
}

static void box_downsample16_2x2(unsigned short *p, int mw, int mh, int fmt16)
{
    int x, y, pw = mw * 2;

    for (y = 0; y < mh; y++) {
        for (x = 0; x < mw; x++) {
            unsigned short v0 = p[(y * 2) * pw + (x * 2)];
            unsigned short v1 = p[(y * 2) * pw + (x * 2) + 1];
            unsigned short v2 = p[(y * 2 + 1) * pw + (x * 2)];
            unsigned short v3 = p[(y * 2 + 1) * pw + (x * 2) + 1];

            if (fmt16 == 1) {
                unsigned r = (((v0 >> 11) & 31u) + ((v1 >> 11) & 31u) + ((v2 >> 11) & 31u) + ((v3 >> 11) & 31u) + 2u) >> 2;
                unsigned g = (((v0 >> 5) & 63u) + ((v1 >> 5) & 63u) + ((v2 >> 5) & 63u) + ((v3 >> 5) & 63u) + 2u) >> 2;
                unsigned b = ((v0 & 31u) + (v1 & 31u) + (v2 & 31u) + (v3 & 31u) + 2u) >> 2;
                p[y * mw + x] = (unsigned short)((r << 11) | (g << 5) | b);
            } else if (fmt16 == 2) {
                unsigned r = (((v0 >> 11) & 31u) + ((v1 >> 11) & 31u) + ((v2 >> 11) & 31u) + ((v3 >> 11) & 31u) + 2u) >> 2;
                unsigned g = (((v0 >> 6) & 31u) + ((v1 >> 6) & 31u) + ((v2 >> 6) & 31u) + ((v3 >> 6) & 31u) + 2u) >> 2;
                unsigned b = (((v0 >> 1) & 31u) + ((v1 >> 1) & 31u) + ((v2 >> 1) & 31u) + ((v3 >> 1) & 31u) + 2u) >> 2;
                unsigned a = (((v0 & 1u) + (v1 & 1u) + (v2 & 1u) + (v3 & 1u)) >= 2u) ? 1u : 0u;
                p[y * mw + x] = (unsigned short)((r << 11) | (g << 6) | (b << 1) | a);
            } else {
                unsigned r = (((v0 >> 12) & 15u) + ((v1 >> 12) & 15u) + ((v2 >> 12) & 15u) + ((v3 >> 12) & 15u) + 2u) >> 2;
                unsigned g = (((v0 >> 8) & 15u) + ((v1 >> 8) & 15u) + ((v2 >> 8) & 15u) + ((v3 >> 8) & 15u) + 2u) >> 2;
                unsigned b = (((v0 >> 4) & 15u) + ((v1 >> 4) & 15u) + ((v2 >> 4) & 15u) + ((v3 >> 4) & 15u) + 2u) >> 2;
                unsigned a = (((v0 & 15u) + (v1 & 15u) + (v2 & 15u) + (v3 & 15u) + 2u) >> 2);
                p[y * mw + x] = (unsigned short)((r << 12) | (g << 8) | (b << 4) | a);
            }
        }
    }
}

/* decodifica len bytes de pixels e sobe a textura ao GL. quiet: falha sem log
 * (kmLoadTexturePart tenta a cada pedaco e so o ultimo completa) */
static int surface_upload(struct surface *s, const unsigned char *data,
                          int len, int quiet)
{
    PvrTexture t;
    unsigned char *rgba;
    int bytes;
    int index;
    int mips;
    uint32 t_start = GETUPTIMEMS();
    unsigned gl_tex0 = __builtin_expect(zprof_mode != 0, 0) ? zp_acc.gpu_tex_ms : 0u;
    int reload;

    if (s == 0 || data == 0 || s->width == 0 || s->height == 0) {
        return -1;
    }
    reload = s->surface != 0;
    t.pixel_format = s->type & 0xffu;
    t.data_format = (s->type >> 8) & 0xffu;
    t.width = s->width;
    t.height = s->height;
    t.data_offset = 0;
    t.size = 0;

    /* P1: Via rapida direta em 16 bpp (sem RGBA8888) quando bpp=16 (padrao Zeebo) */
    if (zstrip_tex_bpp_mode() == 16 && t.pixel_format <= 2u) {
        int npix = (int)(s->width * s->height);
        int fmt16 = 0, opq = 1;
        unsigned short *pix16;

        /* Zero-copy total para retangulos RGB565 (391 dos 441 .PVR do jogo!) */
        if (t.pixel_format == 1u && t.data_format == 0x09u && len >= npix * 2 &&
            (((unsigned long)data & 1ul) == 0ul)) {
            index = zstrip_tex_new_raw16((int)s->width, (int)s->height,
                                         (const unsigned short *)data, 1, 1, 0);
            if (index >= 0) {
                goto upload_done;
            }
        }
        pix16 = (unsigned short *)MALLOC((uint32)npix * 2u);
        if (pix16 != 0) {
            if (pvr_decode_mip_16bpp(&t, 0, data, len, pix16, npix, &fmt16, &opq) == npix) {
                mips = pvr_mip_count(&t);
                if (opq != 1 && !zstrip_tex_filter_nearest()) {
                    alpha_bleed16(pix16, (int)s->width, (int)s->height, fmt16);
                }
                index = zstrip_tex_new_raw16((int)s->width, (int)s->height, pix16, fmt16, opq, mips > 1);
                if (index >= 0 && mips > 1) {
                    int lv;
                    for (lv = 1; lv < mips; lv++) {
                        int mw = (int)(s->width >> lv);
                        int mh = (int)(s->height >> lv);
                        int mfmt = 0, mopq = 1;
                        if (pvr_decode_mip_16bpp(&t, (unsigned int)lv, data, len, pix16, npix, &mfmt, &mopq) == mw * mh) {
                            if (opq != 1 && !zstrip_tex_filter_nearest()) {
                                alpha_bleed16(pix16, mw, mh, fmt16);
                            }
                        } else {
                            box_downsample16_2x2(pix16, mw, mh, fmt16);
                        }
                        zstrip_tex_mip_raw16(index, lv, mw, mh, pix16);
                    }
                }
                FREE(pix16);
                if (index < 0) {
                    zinst_tex_upload(0, s->type, (int)s->width, (int)s->height, -1,
                                     (unsigned)(GETUPTIMEMS() - t_start), reload);
                    return -1;
                }
                goto upload_done;
            }
            FREE(pix16);
        }
    }
    bytes = (int)(s->width * s->height * 4u);
    rgba = (unsigned char *)MALLOC((uint32)bytes);
    if (rgba == 0) {
        return -1;
    }
    if (pvr_decode_mip_rgba8888(&t, 0, data, len, rgba, bytes) <= 0) {
        if (!quiet) {
            zlog("tex", "formato sem decodificador", (int)s->type);
            zinst_tex_upload(0, s->type, (int)s->width, (int)s->height, -1,
                             (unsigned)(GETUPTIMEMS() - t_start), reload);
        }
        FREE(rgba);
        return -1;
    }
    mips = (zstrip_tex_bpp_mode() == 4 || zstrip_tex_bpp_mode() == 8) ? 1 : pvr_mip_count(&t);
    if (!zstrip_tex_filter_nearest()) {
        alpha_bleed(rgba, (int)s->width, (int)s->height);
    }
    index = zstrip_tex_new_mips((int)s->width, (int)s->height, rgba, mips > 1);
    if (index >= 0 && mips > 1) {
        int lv;

        for (lv = 1; lv < mips; lv++) {
            int mw = (int)(s->width >> lv);
            int mh = (int)(s->height >> lv);

            if (pvr_decode_mip_rgba8888(&t, (unsigned int)lv, data, len, rgba, bytes) > 0) {
                if (t.pixel_format != 1u && !zstrip_tex_filter_nearest()) {
                    alpha_bleed(rgba, mw, mh);
                }
            } else {
                box_downsample_2x2(rgba, mw, mh);
            }
            zstrip_tex_mip_level(index, lv, mw, mh, rgba);
        }
    }
    FREE(rgba);
    if (index < 0) {
        zinst_tex_upload(0, s->type, (int)s->width, (int)s->height, -1,
                         (unsigned)(GETUPTIMEMS() - t_start), reload);
        return -1;
    }
upload_done:
    s->surface = (uint32)index + 1u;
    {
        unsigned total_ms = (unsigned)(GETUPTIMEMS() - t_start);

        zinst_tex_upload(1, s->type, (int)s->width, (int)s->height, index, total_ms, reload);
        if (__builtin_expect(zprof_mode != 0, 0)) {
            unsigned gl_dt = zp_acc.gpu_tex_ms - gl_tex0;

            if (total_ms > gl_dt) {
                zp_acc.cpu_io_ms += total_ms - gl_dt;
            }
        }
    }
    return 0;
}

int kmLoadTexture(struct surface *s, const unsigned char *data, int dma,
                  int wait)
{
    (void)dma;
    (void)wait;
    /* o Ninja não diz o tamanho dos dados; o decodificador para no que o
     * formato pede */
    return surface_upload(s, data, 0x7fffffff, 0);
}

/* kmLoadTexturePart: o Ninja (njLoadTexMemFromFile) manda a textura de um
 * ARQUIVO .PVR, como o letreiro da fase (s_stage01.PVR), em pedacos: o
 * deslocamento e o tamanho de cada um. Era um STUB e o TextureSize da
 * superficie ficava 0 (kmCreateTextureSurface nao o preenchia), entao o Ninja
 * nem chamava: nada subia ao GL e o jogo desenhava o quadro branco da
 * textura de erro. Os pedacos se juntam num buffer que cresce; a cada pedaco
 * tenta decodificar com o que ja chegou, e o decodificador recusa enquanto
 * faltar dado (o total so se sabe no ultimo). */
static unsigned char *part_buf;
static unsigned int part_len;
static const struct surface *part_for;

int kmLoadTexturePart(struct surface *s, const unsigned char *data,
                      unsigned int offset, unsigned int size)
{
    unsigned char *grown;
    unsigned int end;

    if (s == 0 || data == 0 || size == 0) {
        return -1;
    }
    zinst_tex_part();
    if (offset == 0 || part_for != s) {
        if (part_buf != 0) {
            FREE(part_buf);
        }
        part_buf = 0;
        part_len = 0;
        part_for = s;
    }
    if (offset > part_len) {
        return -1; /* pedaco fora de ordem */
    }
    end = offset + size;
    grown = (unsigned char *)MALLOC(end);
    if (grown == 0) {
        zlog("tex", "kmLoadTexturePart sem memoria", (int)end);
        return -1;
    }
    if (part_buf != 0) {
        MEMCPY(grown, part_buf, part_len < end ? part_len : end);
        FREE(part_buf);
    }
    MEMCPY(grown + offset, data, size);
    part_buf = grown;
    part_len = end;
    if (surface_upload(s, part_buf, (int)part_len, 1) == 0) {
        FREE(part_buf);
        part_buf = 0;
        part_len = 0;
        part_for = 0;
    }
    return 0;
}

int kmFreeTexture(struct surface *s)
{
    if (s != 0) {
        if (s->surface != 0) {
            zinst_tex_free((int)s->surface - 1);
            zstrip_tex_free((int)s->surface - 1);
        }
        s->surface = 0;
    }
    return 0;
}

/* o índice GL da superfície, ou -1 */
int ztexture_index(const void *surface)
{
    const struct surface *s = (const struct surface *)surface;

    return (s != 0 && s->surface != 0) ? (int)s->surface - 1 : -1;
}

/* kmRenderTexture / kmRenderTextureDirect: captura o framebuffer para a superficie via glCopyTexImage2D */
int kmRenderTexture(struct surface *s)
{
    int idx;

    if (s == 0 || s->width == 0 || s->height == 0) {
        return -1;
    }
    idx = zstrip_copy_fb_to_tex(s->surface != 0 ? (int)s->surface - 1 : -1,
                                (int)s->width, (int)s->height);
    if (idx < 0) {
        return -1;
    }
    s->surface = (uint32)idx + 1u;
    return 0;
}

int kmRenderTextureDirect(struct surface *s)
{
    return kmRenderTexture(s);
}
