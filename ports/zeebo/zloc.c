/* zloc.c — Localizacao PT-BR enxuta (ptbr.ztx) e composicao de acentos UTF-8 24x24.
 *
 * Formato binario 'ZLOC' (0x434f4c5a LE):
 *   uint32 magic = 0x434f4c5a
 *   uint32 count
 *   count x 12 B ordenados por hash64 (FNV-1a 64 bits dos bytes Shift-JIS crus):
 *     uint32 hash_lo, hash_hi
 *     uint32 off_and_len  (bits 0..21 = offset no arquivo, bits 22..31 = tamanho <= 1023)
 *   pool UTF-8 contiguo terminado por '\0' para cada entrada.
 *
 * Carrega ptbr.ztx (~12-25 KB inteiro) numa unica leitura na primeira consulta:
 * zero I/O durante o jogo e ponteiros diretos para o pool UTF-8 quando sem prefixo. */

#include "AEEStdLib.h"
#include "zstrip.h"

static unsigned char *zloc_blob;
static int zloc_blob_sz;
static int zloc_cnt;
static int zloc_probed;
static char zloc_ring[4][512];
static unsigned zloc_ring_idx;
static unsigned char zloc_glyph_buf[72];

static uint32 rd_u32(const unsigned char *p)
{
    return (uint32)p[0] | ((uint32)p[1] << 8) | ((uint32)p[2] << 16) | ((uint32)p[3] << 24);
}

static void fnv1a_64(const char *s, uint32 *out_lo, uint32 *out_hi)
{
    uint32 lo = 0x84222325u;
    uint32 hi = 0xcbf29ce4u;
    const unsigned char *p = (const unsigned char *)s;

    while (*p != 0) {
        unsigned long long prod;

        lo ^= (uint32)(*p++);
        prod = (unsigned long long)lo * 0x1b3ULL;
        hi = hi * 0x1b3u + lo + (uint32)(prod >> 32);
        lo = (uint32)prod;
    }
    *out_lo = lo;
    *out_hi = hi;
}

static void zloc_init_once(void)
{
    int sz;
    unsigned char *buf;

    if (zloc_probed) {
        return;
    }
    zloc_probed = 1;
    sz = zfile_size("ptbr.ztx");
    if (sz < 20 || sz > 262144) {
        return;
    }
    buf = (unsigned char *)MALLOC((uint32)sz + 1u);
    if (buf == 0) {
        return;
    }
    if (zfile_read("ptbr.ztx", buf, sz) != sz || rd_u32(buf) != 0x434f4c5au) {
        FREE(buf);
        return;
    }
    buf[sz] = 0;
    {
        uint32 n = rd_u32(buf + 4);

        if (n == 0 || n > 8192u || 8u + n * 12u > (uint32)sz) {
            FREE(buf);
            return;
        }
        zloc_blob = buf;
        zloc_blob_sz = sz;
        zloc_cnt = (int)n;
    }
}

const char *zloc_translate(const char *text)
{
    char ctrl = 0;
    const char *body;
    uint32 h_lo, h_hi;
    int lo, hi;

    if (text == 0 || text[0] == 0 || zstrip_lang_mode() == 0) {
        return text;
    }
    zloc_init_once();
    if (zloc_cnt <= 0 || zloc_blob == 0) {
        return text;
    }
    body = text;
    if (*body == '\t' || *body == '\a') {
        ctrl = *body++;
    }
    if (*body == 0) {
        return text;
    }
    fnv1a_64(body, &h_lo, &h_hi);
    lo = 0;
    hi = zloc_cnt - 1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        const unsigned char *ent = zloc_blob + 8 + mid * 12;
        uint32 m_lo = rd_u32(ent);
        uint32 m_hi = rd_u32(ent + 4);

        if (h_hi == m_hi && h_lo == m_lo) {
            uint32 ol = rd_u32(ent + 8);
            uint32 off = ol & 0x003fffffu;
            int len = (int)(ol >> 22);

            if (len <= 0 || (int)off + len > zloc_blob_sz) {
                return text;
            }
            if (ctrl == 0 && zloc_blob[off + (uint32)len] == 0) {
                return (const char *)(zloc_blob + off);
            }
            if (len >= 508) {
                return text;
            }
            {
                char *dst = zloc_ring[zloc_ring_idx++ & 3u];
                int k, d = 0;

                if (ctrl != 0) {
                    dst[d++] = ctrl;
                }
                for (k = 0; k < len; k++) {
                    dst[d + k] = (char)zloc_blob[off + (uint32)k];
                }
                dst[d + len] = 0;
                return dst;
            }
        }
        if (h_hi < m_hi || (h_hi == m_hi && h_lo < m_lo)) {
            hi = mid - 1;
        } else {
            lo = mid + 1;
        }
    }
    return text;
}

/* Mapeia UTF-8 2 bytes (U+00A0..U+00FF -> code 0xC280..0xC3BF) para letra ASCII base + diacritico:
 * acc: 0=nenhum, 1=agudo, 2=grave, 3=circunflexo, 4=til, 5=trema, 6=cedilha */
static int utf8_latin1_map(int code, char *out_base, int *out_acc)
{
    int u;

    if ((code & 0xff00) == 0xc200) {
        u = code & 0xff;
    } else if ((code & 0xff00) == 0xc300) {
        u = (code & 0xff) + 0x40;
    } else {
        return 0;
    }
    *out_acc = 0;
    switch (u) {
    case 0xa1: *out_base = '!'; return 1;
    case 0xbf: *out_base = '?'; return 1;
    case 0xc0: *out_base = 'A'; *out_acc = 2; return 1;
    case 0xc1: *out_base = 'A'; *out_acc = 1; return 1;
    case 0xc2: *out_base = 'A'; *out_acc = 3; return 1;
    case 0xc3: *out_base = 'A'; *out_acc = 4; return 1;
    case 0xc4: *out_base = 'A'; *out_acc = 5; return 1;
    case 0xc7: *out_base = 'C'; *out_acc = 6; return 1;
    case 0xc8: *out_base = 'E'; *out_acc = 2; return 1;
    case 0xc9: *out_base = 'E'; *out_acc = 1; return 1;
    case 0xca: *out_base = 'E'; *out_acc = 3; return 1;
    case 0xcc: *out_base = 'I'; *out_acc = 2; return 1;
    case 0xcd: *out_base = 'I'; *out_acc = 1; return 1;
    case 0xce: *out_base = 'I'; *out_acc = 3; return 1;
    case 0xd1: *out_base = 'N'; *out_acc = 4; return 1;
    case 0xd2: *out_base = 'O'; *out_acc = 2; return 1;
    case 0xd3: *out_base = 'O'; *out_acc = 1; return 1;
    case 0xd4: *out_base = 'O'; *out_acc = 3; return 1;
    case 0xd5: *out_base = 'O'; *out_acc = 4; return 1;
    case 0xd9: *out_base = 'U'; *out_acc = 2; return 1;
    case 0xda: *out_base = 'U'; *out_acc = 1; return 1;
    case 0xdb: *out_base = 'U'; *out_acc = 3; return 1;
    case 0xdc: *out_base = 'U'; *out_acc = 5; return 1;
    case 0xe0: *out_base = 'a'; *out_acc = 2; return 1;
    case 0xe1: *out_base = 'a'; *out_acc = 1; return 1;
    case 0xe2: *out_base = 'a'; *out_acc = 3; return 1;
    case 0xe3: *out_base = 'a'; *out_acc = 4; return 1;
    case 0xe4: *out_base = 'a'; *out_acc = 5; return 1;
    case 0xe7: *out_base = 'c'; *out_acc = 6; return 1;
    case 0xe8: *out_base = 'e'; *out_acc = 2; return 1;
    case 0xe9: *out_base = 'e'; *out_acc = 1; return 1;
    case 0xea: *out_base = 'e'; *out_acc = 3; return 1;
    case 0xec: *out_base = 'i'; *out_acc = 2; return 1;
    case 0xed: *out_base = 'i'; *out_acc = 1; return 1;
    case 0xee: *out_base = 'i'; *out_acc = 3; return 1;
    case 0xf1: *out_base = 'n'; *out_acc = 4; return 1;
    case 0xf2: *out_base = 'o'; *out_acc = 2; return 1;
    case 0xf3: *out_base = 'o'; *out_acc = 1; return 1;
    case 0xf4: *out_base = 'o'; *out_acc = 3; return 1;
    case 0xf5: *out_base = 'o'; *out_acc = 4; return 1;
    case 0xf9: *out_base = 'u'; *out_acc = 2; return 1;
    case 0xfa: *out_base = 'u'; *out_acc = 1; return 1;
    case 0xfb: *out_base = 'u'; *out_acc = 3; return 1;
    case 0xfc: *out_base = 'u'; *out_acc = 5; return 1;
    default: return 0;
    }
}

static void set_dot(unsigned char *g, int x, int y)
{
    if (x >= 0 && x < 24 && y >= 0 && y < 24) {
        g[y * 3 + (x >> 3)] |= (unsigned char)(1u << (x & 7));
    }
}

int zloc_utf8_width(int code, const unsigned char *font_widths)
{
    char base;
    int acc;

    if (!utf8_latin1_map(code, &base, &acc)) {
        return -1;
    }
    return (int)font_widths[(int)base - ' '] + 1;
}

const unsigned char *zloc_utf8_glyph(int code, const unsigned char *font_ascii_bytes,
                                     const unsigned char *font_widths)
{
    char base;
    int acc, i, w, cx, top_y;
    const unsigned char *src;

    if (!utf8_latin1_map(code, &base, &acc)) {
        return 0;
    }
    src = font_ascii_bytes + ((int)base - ' ') * 72;
    w = (int)font_widths[(int)base - ' '];
    cx = w / 2;
    if (cx < 3) cx = 3;

    if (base >= 'A' && base <= 'Z' && acc >= 1 && acc <= 5) {
        for (i = 0; i < 9; i++) {
            zloc_glyph_buf[i] = 0;
        }
        for (i = 0; i < 72 - 9; i++) {
            zloc_glyph_buf[i + 9] = src[i];
        }
        top_y = 0;
    } else {
        for (i = 0; i < 72; i++) {
            zloc_glyph_buf[i] = src[i];
        }
        if (base == 'i' && acc >= 1 && acc <= 5) {
            for (i = 0; i < 7 * 3; i++) {
                zloc_glyph_buf[i] = 0;
            }
        }
        top_y = (base >= 'a' && base <= 'z') ? 2 : 0;
    }

    switch (acc) {
    case 1: /* agudo */
        set_dot(zloc_glyph_buf, cx + 2, top_y);
        set_dot(zloc_glyph_buf, cx + 1, top_y);
        set_dot(zloc_glyph_buf, cx + 1, top_y + 1);
        set_dot(zloc_glyph_buf, cx,     top_y + 1);
        set_dot(zloc_glyph_buf, cx,     top_y + 2);
        set_dot(zloc_glyph_buf, cx - 1, top_y + 2);
        break;
    case 2: /* grave */
        set_dot(zloc_glyph_buf, cx - 2, top_y);
        set_dot(zloc_glyph_buf, cx - 1, top_y);
        set_dot(zloc_glyph_buf, cx - 1, top_y + 1);
        set_dot(zloc_glyph_buf, cx,     top_y + 1);
        set_dot(zloc_glyph_buf, cx,     top_y + 2);
        set_dot(zloc_glyph_buf, cx + 1, top_y + 2);
        break;
    case 3: /* circunflexo */
        set_dot(zloc_glyph_buf, cx,     top_y);
        set_dot(zloc_glyph_buf, cx - 1, top_y + 1);
        set_dot(zloc_glyph_buf, cx + 1, top_y + 1);
        set_dot(zloc_glyph_buf, cx - 2, top_y + 2);
        set_dot(zloc_glyph_buf, cx + 2, top_y + 2);
        break;
    case 4: /* til */
        set_dot(zloc_glyph_buf, cx - 3, top_y + 2);
        set_dot(zloc_glyph_buf, cx - 2, top_y + 1);
        set_dot(zloc_glyph_buf, cx - 1, top_y + 1);
        set_dot(zloc_glyph_buf, cx,     top_y + 2);
        set_dot(zloc_glyph_buf, cx + 1, top_y + 2);
        set_dot(zloc_glyph_buf, cx + 2, top_y + 1);
        break;
    case 5: /* trema */
        set_dot(zloc_glyph_buf, cx - 2, top_y + 1);
        set_dot(zloc_glyph_buf, cx - 2, top_y + 2);
        set_dot(zloc_glyph_buf, cx + 2, top_y + 1);
        set_dot(zloc_glyph_buf, cx + 2, top_y + 2);
        break;
    case 6: /* cedilha */
        set_dot(zloc_glyph_buf, cx,     19);
        set_dot(zloc_glyph_buf, cx,     20);
        set_dot(zloc_glyph_buf, cx + 1, 21);
        set_dot(zloc_glyph_buf, cx,     22);
        set_dot(zloc_glyph_buf, cx - 1, 22);
        break;
    default:
        break;
    }
    return zloc_glyph_buf;
}
