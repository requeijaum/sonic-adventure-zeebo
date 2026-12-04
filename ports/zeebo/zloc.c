/* zloc.c — Localizacao multi-idioma enxuta (ptbr.ztx, en.ztx, es.ztx) e UTF-8 24x24.
 *
 * Formato binario 'ZLOC' (0x434f4c5a LE):
 *   uint32 magic = 0x434f4c5a
 *   uint32 count
 *   count x 12 B ordenados por hash64 (FNV-1a 64 bits dos bytes Shift-JIS crus):
 *     uint32 hash_lo, hash_hi
 *     uint32 off_and_len  (bits 0..21 = offset no arquivo, bits 22..31 = tamanho <= 1023)
 *   pool UTF-8 contiguo terminado por '\0' para cada entrada.
 *
 * Carrega o .ztx do idioma ativo (1=PT-BR, 2=EN, 3=ES) numa unica leitura em RAM
 * e troca em tempo real se o usuario mudar o idioma no menu ao vivo L+R+Baixo. */

#include "AEEStdLib.h"
#include "zstrip.h"

static unsigned char *zloc_blob;
static int zloc_blob_sz;
static int zloc_cnt;
static int zloc_loaded_lang = -1;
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
        /* h = (hi << 32) | lo; h *= 0x100000001B3.
         * (lo * prime) soma (lo << 8) ao hi; (hi << 32) * prime soma hi * 0x1b3
         * ao hi (o termo hi << 40 sai dos 64 bits). Antes faltava o (lo << 8) e
         * o hi nunca batia com o hash do gen_ptbr.py: nenhuma traducao casava. */
        prod = (unsigned long long)lo * 0x1b3ULL;
        hi = hi * 0x1b3u + (lo << 8) + (uint32)(prod >> 32);
        lo = (uint32)prod;
    }
    *out_lo = lo;
    *out_hi = hi;
}

static const char *zloc_file_for_lang(int lang)
{
    if (lang == 2) {
        return "en.ztx";
    }
    if (lang == 3) {
        return "es.ztx";
    }
    return "ptbr.ztx";
}

static void zloc_ensure_lang(int lang)
{
    const char *fname;
    int sz;
    unsigned char *buf;

    if (zloc_loaded_lang == lang) {
        return;
    }
    if (zloc_blob != 0) {
        FREE(zloc_blob);
        zloc_blob = 0;
    }
    zloc_blob_sz = 0;
    zloc_cnt = 0;
    zloc_loaded_lang = lang;
    if (lang <= 0 || lang > 3) {
        return;
    }
    fname = zloc_file_for_lang(lang);
    sz = zfile_size(fname);
    if (sz < 20 || sz > 524288) {
        return;
    }
    buf = (unsigned char *)MALLOC((uint32)sz + 1u);
    if (buf == 0) {
        return;
    }
    if (zfile_read(fname, buf, sz) != sz || rd_u32(buf) != 0x434f4c5au) {
        FREE(buf);
        return;
    }
    buf[sz] = 0;
    {
        uint32 n = rd_u32(buf + 4);

        if (n == 0 || n > 16384u || 8u + n * 12u > (uint32)sz) {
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
    int lang = zstrip_lang_mode();
    static int zloc_hits_logged;

    if (text == 0 || text[0] == 0 || lang <= 0) {
        return text;
    }
    zloc_ensure_lang(lang);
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
            if (!zloc_hits_logged) {
                extern void zlog(const char *what, const char *name, int value);

                zloc_hits_logged = 1;
                zlog("loc", "traduzido", lang);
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

                if (ctrl != 0 && zloc_blob[off] != '\t' && zloc_blob[off] != '\a') {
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
 * acc: 0=nenhum, 1=agudo, 2=grave, 3=circunflexo, 4=til, 5=trema, 6=cedilha, 7=invertido (¡ / ¿) */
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
    case 0xa0: *out_base = ' '; return 1;
    case 0xa1: *out_base = '!'; *out_acc = 7; return 1;
    case 0xaa: *out_base = 'a'; *out_acc = 9; return 1; /* ª ordinal feminino */
    case 0xab: *out_base = '"'; return 1;
    case 0xb0: *out_base = 'o'; *out_acc = 8; return 1; /* ° grau */
    case 0xba: *out_base = 'o'; *out_acc = 10; return 1; /* º ordinal masculino */
    case 0xbb: *out_base = '"'; return 1;
    case 0xbf: *out_base = '?'; *out_acc = 7; return 1;
    case 0xdf: *out_base = 's'; return 1; /* ß */
    case 0xc0: *out_base = 'A'; *out_acc = 2; return 1;
    case 0xc1: *out_base = 'A'; *out_acc = 1; return 1;
    case 0xc2: *out_base = 'A'; *out_acc = 3; return 1;
    case 0xc3: *out_base = 'A'; *out_acc = 4; return 1;
    case 0xc4: *out_base = 'A'; *out_acc = 5; return 1;
    case 0xc7: *out_base = 'C'; *out_acc = 6; return 1;
    case 0xc8: *out_base = 'E'; *out_acc = 2; return 1;
    case 0xc9: *out_base = 'E'; *out_acc = 1; return 1;
    case 0xca: *out_base = 'E'; *out_acc = 3; return 1;
    case 0xcb: *out_base = 'E'; *out_acc = 5; return 1;
    case 0xcc: *out_base = 'I'; *out_acc = 2; return 1;
    case 0xcd: *out_base = 'I'; *out_acc = 1; return 1;
    case 0xce: *out_base = 'I'; *out_acc = 3; return 1;
    case 0xcf: *out_base = 'I'; *out_acc = 5; return 1;
    case 0xd1: *out_base = 'N'; *out_acc = 4; return 1;
    case 0xd2: *out_base = 'O'; *out_acc = 2; return 1;
    case 0xd3: *out_base = 'O'; *out_acc = 1; return 1;
    case 0xd4: *out_base = 'O'; *out_acc = 3; return 1;
    case 0xd5: *out_base = 'O'; *out_acc = 4; return 1;
    case 0xd6: *out_base = 'O'; *out_acc = 5; return 1;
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
    case 0xeb: *out_base = 'e'; *out_acc = 5; return 1;
    case 0xec: *out_base = 'i'; *out_acc = 2; return 1;
    case 0xed: *out_base = 'i'; *out_acc = 1; return 1;
    case 0xee: *out_base = 'i'; *out_acc = 3; return 1;
    case 0xef: *out_base = 'i'; *out_acc = 5; return 1;
    case 0xf1: *out_base = 'n'; *out_acc = 4; return 1;
    case 0xf2: *out_base = 'o'; *out_acc = 2; return 1;
    case 0xf3: *out_base = 'o'; *out_acc = 1; return 1;
    case 0xf4: *out_base = 'o'; *out_acc = 3; return 1;
    case 0xf5: *out_base = 'o'; *out_acc = 4; return 1;
    case 0xf6: *out_base = 'o'; *out_acc = 5; return 1;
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

static int get_dot(const unsigned char *g, int x, int y)
{
    if (x < 0 || x >= 24 || y < 0 || y >= 24) {
        return 0;
    }
    return (g[y * 3 + (x >> 3)] >> (x & 7)) & 1;
}

int zloc_utf8_width(int code, const unsigned char *font_widths)
{
    char base;
    int acc;

    if (!utf8_latin1_map(code, &base, &acc)) {
        return -1;
    }
    if (acc >= 8 && acc <= 10) {
        return 10;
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
    /* Simbolos sobrescritos ° (8), ª (9) e º (10), ex.: "nº 1" nas dicas da Tikal */
    if (acc >= 8 && acc <= 10) {
        int x;
        for (i = 0; i < 72; i++) {
            zloc_glyph_buf[i] = 0;
        }
        /* Anel superior compacto (x=2..7, y=3..8) */
        for (x = 3; x <= 6; x++) {
            set_dot(zloc_glyph_buf, x, 3);
            set_dot(zloc_glyph_buf, x, 8);
        }
        for (i = 4; i <= 7; i++) {
            set_dot(zloc_glyph_buf, 2, i);
            set_dot(zloc_glyph_buf, 7, i);
        }
        if (acc == 9) { /* perna direita do 'a' em ª */
            set_dot(zloc_glyph_buf, 8, 7);
            set_dot(zloc_glyph_buf, 8, 8);
        }
        if (acc == 9 || acc == 10) { /* traco sublinhado de ª / º */
            for (x = 2; x <= 7; x++) {
                set_dot(zloc_glyph_buf, x, 10);
                set_dot(zloc_glyph_buf, x, 11);
            }
        }
        return zloc_glyph_buf;
    }
    src = font_ascii_bytes + ((int)base - ' ') * 72;
    w = (int)font_widths[(int)base - ' '];
    cx = w / 2;
    if (cx < 3) cx = 3;

    /* Pontuacao invertida espanhola (¡ e ¿): rotacao de 180 graus dentro da caixa w x 22 */
    if (acc == 7) {
        int x, y;
        for (i = 0; i < 72; i++) {
            zloc_glyph_buf[i] = 0;
        }
        for (y = 0; y < 22; y++) {
            for (x = 0; x < w; x++) {
                if (get_dot(src, x, y)) {
                    set_dot(zloc_glyph_buf, (w - 1) - x, 22 - y);
                }
            }
        }
        return zloc_glyph_buf;
    }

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
