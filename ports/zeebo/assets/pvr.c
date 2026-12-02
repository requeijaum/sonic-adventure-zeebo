/* sa1-zeebo — parser/decoder de texturas PVM/PVRT (Sega/Dreamcast).
 *
 * O campo fmt do PVRT: byte baixo = pixel format; byte seguinte = "image data
 * type" (sega-pvr): 0x01 square twiddled, 0x02 twiddled+mipmap, 0x03 VQ,
 * 0x04 VQ+mipmap, 0x05 8bpp CLUT, 0x06 4bpp CLUT, 0x07 8bpp direct,
 * 0x08 4bpp direct, 0x09 rectangle, 0x0D rectangle twiddled, 0x10 small VQ,
 * 0x11 small VQ+mipmap, 0x12 square twiddled+mipmap.
 *
 * Distribuicao medida nos 441 PVR do jogo: 0x09 rectangle (391), 0x02 (21),
 * 0x01 (20), 0x11 (4), 0x04 (3), 0x03 (2).
 */
#include "pvr.h"

static unsigned int rd16(const unsigned char *p)
{
    return (unsigned int)p[0] | ((unsigned int)p[1] << 8);
}

static unsigned int rd32(const unsigned char *p)
{
    return (unsigned int)p[0] | ((unsigned int)p[1] << 8) |
           ((unsigned int)p[2] << 16) | ((unsigned int)p[3] << 24);
}

int pvr_scan(const unsigned char *buf, int len, PvrTexture *out, int max)
{
    int count = 0;
    int i = 0;

    if (!buf || len < 16 || max < 0 || (out && max == 0))
        return 0;

    while (i <= len - 16) {
        if (buf[i] == 'P' && buf[i + 1] == 'V' && buf[i + 2] == 'R' &&
            buf[i + 3] == 'T') {
            unsigned int size = rd32(buf + i + 4);
            unsigned int fmt = rd32(buf + i + 8);
            unsigned int w = rd16(buf + i + 12);
            unsigned int h = rd16(buf + i + 14);

            if (size >= 8u && size <= (unsigned int)(len - i - 8) &&
                w >= 1 && w <= 4096 && h >= 1 && h <= 4096) {
                if (out && count < max) {
                    out[count].pixel_format = fmt & 0xff;
                    out[count].data_format = (fmt >> 8) & 0xff;
                    out[count].width = w;
                    out[count].height = h;
                    out[count].data_offset = (unsigned int)(i + 16);
                    out[count].size = size;
                }
                count++;
                i += (int)size + 8;
                continue;
            }
        }
        i++;
    }
    return count;
}

/* Mascaras de aritmetica tesseral (Morton Z-order, ref: Morton-Z-Code-C-library, MIT):
 * para qualquer textura twiddled potencia de 2 (quadrada w==h OU retangular w!=h),
 * incrementar X ou Y no espaco espalhado reduz-se a `m = (m - mask) & mask` (2 instrucoes
 * ALU no ARM11, zero LUT, zero laco de 16 bits e escrita sequencial em linha de cache). */
static void pvr_tesseral_masks(unsigned int w, unsigned int h,
                               unsigned int *out_mx, unsigned int *out_my)
{
    unsigned int m = w < h ? w : h;
    /* m e potencia de 2: (m * m - 1) cobre os pares intercalados (bit 0 = Y, bit 1 = X) */
    unsigned int sq_mask = (m * m) - 1u;
    unsigned int my = 0x55555555u & sq_mask;

    if (h > w) {
        my |= ~sq_mask; /* bits altos contiguos pertencem a Y quando h > w */
    }
    *out_my = my;
    *out_mx = ~my;
}

/* compactacao escalar de Morton (usada apenas em chamadas pontuais a pvr_untwiddle_index) */
static unsigned int morton_compact(unsigned int w)
{
    w &= 0x55555555u;
    w = (w ^ (w >> 1)) & 0x33333333u;
    w = (w ^ (w >> 2)) & 0x0f0f0f0fu;
    w = (w ^ (w >> 4)) & 0x00ff00ffu;
    w = (w ^ (w >> 8)) & 0x0000ffffu;
    return w;
}

unsigned int pvr_untwiddle_index(unsigned int w, unsigned int h, unsigned int p)
{
    unsigned int ddx = 1, ddy = w, q = 0;
    int i;

    /* quadrada de lado potencia de 2 (quase todas): o bit 0 de p e o bit 0 de y, o bit 1 o
     * de x, e assim por diante (o laco abaixo, sem as 16 voltas por pixel) */
    if (w == h && w != 0 && (w & (w - 1)) == 0) {
        return morton_compact(p) * w + morton_compact(p >> 1);
    }

    for (i = 0; i < 16; i++) {
        h >>= 1;
        if (h) {
            if (p & 1)
                q |= ddy;
            p >>= 1;
        }
        ddy <<= 1;
        w >>= 1;
        if (w) {
            if (p & 1)
                q |= ddx;
            p >>= 1;
        }
        ddx <<= 1;
    }
    return q;
}

static int pvr_expand(unsigned int pixel_format, unsigned int v,
                      unsigned char *out)
{
    unsigned int r, g, b, a = 255;
    switch (pixel_format) {
    case 0: /* ARGB1555 */
        a = (v >> 15) & 1 ? 255 : 0;
        r = (v >> 10) & 0x1f;
        g = (v >> 5) & 0x1f;
        b = v & 0x1f;
        out[0] = (unsigned char)((r << 3) | (r >> 2));
        out[1] = (unsigned char)((g << 3) | (g >> 2));
        out[2] = (unsigned char)((b << 3) | (b >> 2));
        out[3] = (unsigned char)a;
        return 0;
    case 1: /* RGB565 */
        r = (v >> 11) & 0x1f;
        g = (v >> 5) & 0x3f;
        b = v & 0x1f;
        out[0] = (unsigned char)((r << 3) | (r >> 2));
        out[1] = (unsigned char)((g << 2) | (g >> 4));
        out[2] = (unsigned char)((b << 3) | (b >> 2));
        out[3] = 255;
        return 0;
    case 2: /* ARGB4444 */
        a = (v >> 12) & 0x0f;
        r = (v >> 8) & 0x0f;
        g = (v >> 4) & 0x0f;
        b = v & 0x0f;
        out[0] = (unsigned char)((r << 4) | r);
        out[1] = (unsigned char)((g << 4) | g);
        out[2] = (unsigned char)((b << 4) | b);
        out[3] = (unsigned char)((a << 4) | a);
        return 0;
    default:
        return -1;
    }
}

static unsigned char pvr_clamp8(int v)
{
    return v < 0 ? 0 : (v > 255 ? 255 : (unsigned char)v);
}

/* Offset em bytes do nivel `mw x mw` numa textura twiddled+mipmap (0x02 ou 0x12).
 * Os mips ficam do menor (1x1) para o maior (w x w), precedidos por 2 bytes (0x02) ou
 * 6 bytes (0x12) de preenchimento. */
static int pvr_twiddled_mip_offset(unsigned int type, unsigned int mw, int *offset)
{
    unsigned int s;
    int off;

    if (!offset || mw == 0 || (mw & (mw - 1)) != 0)
        return -1;
    if (type != 0x02 && type != 0x12)
        return -1;
    off = (type == 0x12) ? 6 : 2;
    for (s = 1; s < mw; s <<= 1)
        off += (int)(s * s * 2u);
    *offset = off;
    return 0;
}

/* Numero de entradas do codebook VQ (8 bytes cada): 256 no VQ normal; no
 * small VQ, 16/32/128/256 conforme a largura (0x10) ou 16/64/256 (0x11). */
static int pvr_vq_codebook_entries(unsigned int type, unsigned int w)
{
    if (type == 0x03 || type == 0x04)
        return 256;
    if (type == 0x10) {
        if (w <= 16)
            return 16;
        if (w == 32)
            return 32;
        if (w == 64)
            return 128;
        return 256;
    }
    if (type == 0x11) {
        if (w <= 16)
            return 16;
        if (w == 32)
            return 64;
        return 256;
    }
    return -1;
}

/* Deslocamento em bytes apos o codebook do nivel `mw x mw` numa textura VQ+mipmap:
 * 1 byte para o 1x1, seguido por (s/2)*(s/2) bytes para cada nivel s >= 2. */
static int pvr_vq_mip_offset(unsigned int mw, int *out)
{
    unsigned int s;
    int off = 1;

    if (!out || mw == 0 || (mw & (mw - 1)) != 0)
        return -1;
    if (mw == 1) {
        *out = 0;
        return 0;
    }
    for (s = 2; s < mw; s <<= 1)
        off += (int)((s / 2u) * (s / 2u));
    *out = off;
    return 0;
}

/* YUV422 (y u v) -> RGBA8888, coeficientes BT.601 usados pelo PVR. */
static void pvr_yuv_to_rgba(unsigned int y, unsigned int u, unsigned int v,
                            unsigned char *out)
{
    int u2 = (int)u - 128;
    int v2 = (int)v - 128;
    int r = (int)y + (11 * v2) / 8;
    int g = (int)y - (11 * u2) / 32 - (11 * v2) / 16;
    int b = (int)y + (55 * u2) / 32;
    out[0] = pvr_clamp8(r);
    out[1] = pvr_clamp8(g);
    out[2] = pvr_clamp8(b);
    out[3] = 255;
}

int pvr_mip_count(const PvrTexture *t)
{
    unsigned int w, h, type, levels = 1;

    if (!t || t->pixel_format > 3)
        return 0;
    w = t->width;
    h = t->height;
    if (w == 0 || w > 4096u || h == 0 || h > 4096u)
        return 0;
    type = t->data_format;
    if (type == 0x02 || type == 0x12 || type == 0x04 || type == 0x11) {
        if (w != h || (w & (w - 1)) != 0)
            return 0;
        if ((type == 0x04 || type == 0x11) && w < 2)
            return 0;
        while ((1u << (levels - 1u)) < w)
            levels++;
        return (int)levels;
    }
    return 1;
}

int pvr_decode_mip_rgba8888(const PvrTexture *t, unsigned int level,
                            const unsigned char *data, int data_len,
                            unsigned char *dst, int dst_cap)
{
    unsigned int bw0, bh0, w, h, n, p;
    unsigned int type;
    int twiddled, rect, vq, has_mips;
    int mip_base = 0;

    if (!t || !data || !dst || data_len <= 0 || dst_cap <= 0)
        return -1;
    if (t->pixel_format > 3)
        return -1; /* bumpmap nao suportado */

    bw0 = t->width;
    bh0 = t->height;
    /* The supported dimension bound makes all texel/byte products fit int. */
    if (bw0 == 0 || bw0 > 4096u || bh0 == 0 || bh0 > 4096u)
        return -1;

    type = t->data_format;
    twiddled = (type == 0x01 || type == 0x02 || type == 0x12);
    rect = (type == 0x09);
    vq = (type == 0x03 || type == 0x04 || type == 0x10 || type == 0x11);
    has_mips = (type == 0x02 || type == 0x12 || type == 0x04 || type == 0x11);

    if ((twiddled || vq) && ((bw0 & (bw0 - 1)) || (bh0 & (bh0 - 1))))
        return -1;
    if (vq && (bw0 < 2 || bh0 < 2))
        return -1;
    if (has_mips && bw0 != bh0)
        return -1;
    if (level > 0 && !has_mips)
        return -1;
    if (level >= 16 || (bw0 >> level) == 0)
        return -1;

    w = bw0 >> level;
    h = bh0 >> level;
    n = w * h;
    if (n > (unsigned int)dst_cap / 4u)
        return -1;

    if ((type == 0x02 || type == 0x12) &&
        pvr_twiddled_mip_offset(type, w, &mip_base) != 0)
        return -1;

    if (t->pixel_format == 3) { /* YUV422 */
        if (!rect || (w & 1) || data_len < (int)n * 2)
            return -1;
        for (p = 0; p < n; p += 2) {
            unsigned int u = data[p * 2];
            unsigned int y0 = data[p * 2 + 1];
            unsigned int v = data[p * 2 + 2];
            unsigned int y1 = data[p * 2 + 3];
            pvr_yuv_to_rgba(y0, u, v, dst + (p * 4));
            pvr_yuv_to_rgba(y1, u, v, dst + ((p + 1) * 4));
        }
        return (int)(n * 4);
    }

    if (vq) {
        /* VQ: codebook (entradas de 8 bytes, dimensionado pela largura base bw0) +
         * 1 byte/bloco (w/2 x h/2). Com mipmap, a cadeia fica entre o codebook e a base. */
        int entries = pvr_vq_codebook_entries(type, bw0);
        int indices_offset;
        if (entries < 0)
            return -1;
        indices_offset = entries * 8;
        if (type == 0x04 || type == 0x11) {
            int mip_bytes;
            if (pvr_vq_mip_offset(w, &mip_bytes) != 0)
                return -1;
            indices_offset += mip_bytes;
        }
        if (w == 1) {
            /* Nivel 1x1 VQ: 1 indice na tabela de codewords; media dos 4 texels do bloco 2x2 */
            unsigned int idx, k;
            const unsigned char *cb;
            unsigned char c[4][4];
            if (data_len < indices_offset + 1)
                return -1;
            idx = data[indices_offset];
            if (idx >= (unsigned int)entries)
                return -1;
            cb = data + idx * 8;
            for (k = 0; k < 4; k++) {
                unsigned int tk = (unsigned int)cb[k * 2] | ((unsigned int)cb[k * 2 + 1] << 8);
                if (pvr_expand(t->pixel_format, tk, c[k]) != 0)
                    return -1;
            }
            for (k = 0; k < 4; k++) {
                dst[k] = (unsigned char)(((unsigned int)c[0][k] + c[1][k] + c[2][k] + c[3][k] + 2u) >> 2);
            }
            return 4;
        }
        {
            unsigned int bw = w / 2, bh = h / 2, blocks = bw * bh;
            if (data_len < indices_offset ||
                blocks > (unsigned int)(data_len - indices_offset))
                return -1;
            /* Validate the entire index plane before dereferencing any codeword. */
            for (p = 0; p < blocks; p++)
                if (data[indices_offset + p] >= (unsigned int)entries)
                    return -1;
            /* Passo tesseral em ordem de varredura (by, bx): escreve 2 linhas contiguas em dst */
            {
                unsigned int mask_x, mask_y, step_x = (bh > 1u) ? 2u : 1u, my = 0, by;
                pvr_tesseral_masks(bw, bh, &mask_x, &mask_y);
                for (by = 0; by < bh; by++, my = (my - mask_y) & mask_y) {
                    unsigned int mx = 0, bx;
                    unsigned char *row0 = dst + (by * 2u) * w * 4u;
                    unsigned char *row1 = row0 + w * 4u;
                    for (bx = 0; bx < bw; bx++, mx = ((mx | mask_y) + step_x) & mask_x) {
                        unsigned int idx = data[indices_offset + (mx | my)];
                        const unsigned char *cb = data + idx * 8;
                        unsigned int t0 = (unsigned int)cb[0] | ((unsigned int)cb[1] << 8);
                        unsigned int t1 = (unsigned int)cb[2] | ((unsigned int)cb[3] << 8);
                        unsigned int t2 = (unsigned int)cb[4] | ((unsigned int)cb[5] << 8);
                        unsigned int t3 = (unsigned int)cb[6] | ((unsigned int)cb[7] << 8);
                        if (pvr_expand(t->pixel_format, t0, row0 + bx * 8u) != 0 ||
                            pvr_expand(t->pixel_format, t2, row0 + bx * 8u + 4u) != 0 ||
                            pvr_expand(t->pixel_format, t1, row1 + bx * 8u) != 0 ||
                            pvr_expand(t->pixel_format, t3, row1 + bx * 8u + 4u) != 0)
                            return -1;
                    }
                }
            }
            return (int)(n * 4);
        }
    }

    if (!rect && !twiddled)
        return -1; /* paleta / rectangle twiddled ainda nao suportados */

    if (data_len < mip_base || (int)n * 2 > data_len - mip_base)
        return -1;

    if (rect) {
        const unsigned char *src = data + mip_base;
        for (p = 0; p < n; p++) {
            unsigned int v = (unsigned int)src[p * 2] | ((unsigned int)src[p * 2 + 1] << 8);
            if (pvr_expand(t->pixel_format, v, dst + (p * 4)) != 0)
                return -1;
        }
    } else {
        unsigned int mask_x, mask_y, step_x = (h > 1u) ? 2u : 1u, my = 0, y;
        const unsigned char *src = data + mip_base;
        unsigned char *out = dst;
        pvr_tesseral_masks(w, h, &mask_x, &mask_y);
        for (y = 0; y < h; y++, my = (my - mask_y) & mask_y) {
            unsigned int mx = 0, x;
            for (x = 0; x < w; x++, mx = ((mx | mask_y) + step_x) & mask_x, out += 4) {
                unsigned int boff = (mx | my) * 2u;
                unsigned int v = (unsigned int)src[boff] | ((unsigned int)src[boff + 1] << 8);
                if (pvr_expand(t->pixel_format, v, out) != 0)
                    return -1;
            }
        }
    }
    return (int)(n * 4);
}

int pvr_decode_rgba8888(const PvrTexture *t, const unsigned char *data,
                        int data_len, unsigned char *dst, int dst_cap)
{
    return pvr_decode_mip_rgba8888(t, 0, data, data_len, dst, dst_cap);
}

static unsigned short pvr_word_to_gles16(unsigned int pf, unsigned int v)
{
    if (pf == 1u) { /* RGB565 -> RGB565 identico */
        return (unsigned short)v;
    }
    if (pf == 0u) { /* ARGB1555 -> RGBA5551 */
        return (unsigned short)(((v & 0x7fffu) << 1) | ((v >> 15) & 1u));
    }
    /* ARGB4444 -> RGBA4444 */
    return (unsigned short)(((v & 0x0fffu) << 4) | ((v >> 12) & 0x0fu));
}

int pvr_decode_mip_16bpp(const PvrTexture *t, unsigned int level,
                         const unsigned char *data, int data_len,
                         unsigned short *dst, int dst_pixels,
                         int *out_fmt16, int *out_opq)
{
    unsigned int bw0, bh0, w, h, n, p, pf, type;
    int twiddled, rect, vq, has_mips, mip_base = 0;
    int any_zero = 0, any_mid = 0;

    if (!t || !data || !dst || data_len <= 0 || dst_pixels <= 0)
        return -1;
    pf = t->pixel_format;
    if (pf > 2u)
        return -1; /* YUV422 usa a via RGBA8888 */
    bw0 = t->width;
    bh0 = t->height;
    if (bw0 == 0 || bw0 > 4096u || bh0 == 0 || bh0 > 4096u)
        return -1;
    type = t->data_format;
    twiddled = (type == 0x01 || type == 0x02 || type == 0x12);
    rect = (type == 0x09);
    vq = (type == 0x03 || type == 0x04 || type == 0x10 || type == 0x11);
    has_mips = (type == 0x02 || type == 0x12 || type == 0x04 || type == 0x11);
    if ((twiddled || vq) && ((bw0 & (bw0 - 1)) || (bh0 & (bh0 - 1))))
        return -1;
    if (vq && (bw0 < 2 || bh0 < 2))
        return -1;
    if (has_mips && bw0 != bh0)
        return -1;
    if (level > 0 && !has_mips)
        return -1;
    if (level >= 16 || (bw0 >> level) == 0)
        return -1;
    w = bw0 >> level;
    h = bh0 >> level;
    n = w * h;
    if (n > (unsigned int)dst_pixels)
        return -1;
    if ((type == 0x02 || type == 0x12) && pvr_twiddled_mip_offset(type, w, &mip_base) != 0)
        return -1;

    if (out_fmt16)
        *out_fmt16 = (pf == 1u) ? 1 : ((pf == 0u) ? 2 : 3);

    if (vq) {
        int entries = pvr_vq_codebook_entries(type, bw0);
        int indices_offset, e;
        unsigned short cb16[256][4];

        if (entries < 0)
            return -1;
        indices_offset = entries * 8;
        if (type == 0x04 || type == 0x11) {
            int mip_bytes;
            if (pvr_vq_mip_offset(w, &mip_bytes) != 0)
                return -1;
            indices_offset += mip_bytes;
        }
        if (data_len < entries * 8)
            return -1;
        for (e = 0; e < entries; e++) {
            const unsigned char *cb = data + e * 8;
            int k;
            for (k = 0; k < 4; k++) {
                unsigned int tk = (unsigned int)cb[k * 2] | ((unsigned int)cb[k * 2 + 1] << 8);
                cb16[e][k] = pvr_word_to_gles16(pf, tk);
            }
        }
        if (w == 1) {
            unsigned int idx;
            unsigned char rgba1[4];
            if (data_len < indices_offset + 1)
                return -1;
            idx = data[indices_offset];
            if (idx >= (unsigned int)entries)
                return -1;
            if (pvr_decode_mip_rgba8888(t, level, data, data_len, rgba1, 4) != 4)
                return -1;
            if (pf == 1u) {
                dst[0] = (unsigned short)(((rgba1[0] >> 3) << 11) | ((rgba1[1] >> 2) << 5) | (rgba1[2] >> 3));
            } else if (pf == 0u) {
                dst[0] = (unsigned short)(((rgba1[0] >> 3) << 11) | ((rgba1[1] >> 3) << 6) | ((rgba1[2] >> 3) << 1) | (rgba1[3] >> 7));
            } else {
                dst[0] = (unsigned short)(((rgba1[0] >> 4) << 12) | ((rgba1[1] >> 4) << 8) | ((rgba1[2] >> 4) << 4) | (rgba1[3] >> 4));
            }
            if (out_opq) *out_opq = 1;
            return 1;
        }
        {
            unsigned int bw = w >> 1, bh = h >> 1, blocks = bw * bh;
            unsigned int mask_x, mask_y, step_x = (bh > 1u) ? 2u : 1u, my = 0, by;

            if (data_len < indices_offset || blocks > (unsigned int)(data_len - indices_offset))
                return -1;
            for (p = 0; p < blocks; p++) {
                if (data[indices_offset + p] >= (unsigned int)entries)
                    return -1;
            }
            pvr_tesseral_masks(bw, bh, &mask_x, &mask_y);
            for (by = 0; by < bh; by++, my = (my - mask_y) & mask_y) {
                unsigned int mx = 0, bx;
                unsigned short *row0 = dst + (by * 2u) * w;
                unsigned short *row1 = row0 + w;
                for (bx = 0; bx < bw; bx++, mx = ((mx | mask_y) + step_x) & mask_x) {
                    const unsigned short *cw = cb16[data[indices_offset + (mx | my)]];
                    row0[bx * 2u] = cw[0];
                    row0[bx * 2u + 1u] = cw[2];
                    row1[bx * 2u] = cw[1];
                    row1[bx * 2u + 1u] = cw[3];
                    if (pf != 1u && out_opq) {
                        int k;
                        for (k = 0; k < 4; k++) {
                            unsigned int a = (pf == 0u) ? (cw[k] & 1u) : (cw[k] & 0x0fu);
                            if (a == 0u) any_zero = 1;
                            else if (pf == 2u && a != 0x0fu) any_mid = 1;
                        }
                    }
                }
            }
            if (out_opq) {
                *out_opq = (pf == 1u || (!any_zero && !any_mid)) ? 1 : (any_mid ? 0 : 2);
            }
            return (int)n;
        }
    }

    if (!rect && !twiddled)
        return -1;
    if (data_len < mip_base || (int)n * 2 > data_len - mip_base)
        return -1;

    if (rect) {
        const unsigned char *src = data + mip_base;
        for (p = 0; p < n; p++) {
            unsigned int v = (unsigned int)src[p * 2] | ((unsigned int)src[p * 2 + 1] << 8);
            unsigned short g16 = pvr_word_to_gles16(pf, v);
            dst[p] = g16;
            if (pf != 1u && out_opq) {
                unsigned int a = (pf == 0u) ? (g16 & 1u) : (g16 & 0x0fu);
                if (a == 0u) any_zero = 1;
                else if (pf == 2u && a != 0x0fu) any_mid = 1;
            }
        }
    } else {
        unsigned int mask_x, mask_y, step_x = (h > 1u) ? 2u : 1u, my = 0, y;
        const unsigned char *src = data + mip_base;
        unsigned short *out = dst;

        pvr_tesseral_masks(w, h, &mask_x, &mask_y);
        for (y = 0; y < h; y++, my = (my - mask_y) & mask_y) {
            unsigned int mx = 0, x;
            for (x = 0; x < w; x++, mx = ((mx | mask_y) + step_x) & mask_x) {
                unsigned int boff = (mx | my) * 2u;
                unsigned int v = (unsigned int)src[boff] | ((unsigned int)src[boff + 1] << 8);
                unsigned short g16 = pvr_word_to_gles16(pf, v);

                *out++ = g16;
                if (pf != 1u && out_opq) {
                    unsigned int a = (pf == 0u) ? (g16 & 1u) : (g16 & 0x0fu);
                    if (a == 0u) any_zero = 1;
                    else if (pf == 2u && a != 0x0fu) any_mid = 1;
                }
            }
        }
    }
    if (out_opq) {
        *out_opq = (pf == 1u || (!any_zero && !any_mid)) ? 1 : (any_mid ? 0 : 2);
    }
    return (int)n;
}
