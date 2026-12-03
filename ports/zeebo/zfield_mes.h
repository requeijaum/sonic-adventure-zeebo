/* zfield_mes.h — relocacao estrutural de struct field_messages (*_mes_*.bin).
 *
 * Station Square (adv00: ss_mes_*.bin) linka field_messages em 0x0cb48000, mas
 * Mystic Ruins (adv02: mr_mes_*.bin) e Past (adv03: past_mes_*.bin) linkam em
 * 0x0cb4a000 (+0x2000). Alem disso, os arrays de ponteiros runs[] ficam
 * intercalados com as strings Shift-JIS no arquivo, entao varrer palavras de 4 B
 * pelo intervalo de enderecos corrompe caracteres japoneses cujo 4o byte seja
 * 0x0c ou 0x8c (ex.: 0x0c968e0a).
 *
 * Esta rotina infere a base DC real do binario a partir de table_ptr (w[1]) e
 * caminha apenas a arvore estrutural:
 *   field_messages.table -> script_row[0..N-1] -> contagem de ramos em script
 *   -> runs[] (um array de char* terminado em NULL por ramo).
 * Cabecalho C89 puro compartilhado entre zgdfs.c (ARM32) e ninja/selftest.c (host). */
#ifndef ZFIELD_MES_H
#define ZFIELD_MES_H

static unsigned int zfm_read_u32(const unsigned char *b, unsigned int off)
{
    return (unsigned int)b[off] |
           ((unsigned int)b[off + 1u] << 8) |
           ((unsigned int)b[off + 2u] << 16) |
           ((unsigned int)b[off + 3u] << 24);
}

static void zfm_write_u32(unsigned char *b, unsigned int off, unsigned int v)
{
    b[off]      = (unsigned char)(v & 0xffu);
    b[off + 1u] = (unsigned char)((v >> 8) & 0xffu);
    b[off + 2u] = (unsigned char)((v >> 16) & 0xffu);
    b[off + 3u] = (unsigned char)((v >> 24) & 0xffu);
}

static short zfm_read_s16(const unsigned char *b, unsigned int off)
{
    unsigned int u = (unsigned int)b[off] | ((unsigned int)b[off + 1u] << 8);
    return (short)u;
}

static int zfm_is_dc_in_file(unsigned int v, unsigned int dc_base, unsigned int ubytes)
{
    unsigned int top = v >> 29;
    unsigned int a = v & 0x1fffffffu;

    return (top == 0u || top == 4u) && a >= dc_base && a < dc_base + ubytes;
}

static int zfield_mes_relocate(void *buf, int bytes, unsigned int target_base)
{
    unsigned char *b = (unsigned char *)buf;
    unsigned int ubytes;
    unsigned int table_ptr, dc_raw, dc_base, t_off;
    unsigned int min_tgt, pos, n_rows, r;
    int moved = 0;

    if (b == 0 || bytes < 8 || ((unsigned long)buf & 3u) != 0) {
        return 0;
    }
    ubytes = (unsigned int)bytes;
    table_ptr = zfm_read_u32(b, 4u);
    if ((table_ptr >> 29) != 0u && (table_ptr >> 29) != 4u) {
        return 0; /* ja relocado ou nao e um *_mes_*.bin do DC */
    }
    dc_raw = table_ptr & 0x1fffffffu;
    if (dc_raw < 0x0cb48000u || dc_raw >= 0x0cb50000u) {
        return 0;
    }
    /* table_off <= 0x0adc nos 20 *_mes_*.bin: mascara 8 KB separa 0x0cb48000 vs 0x0cb4a000 */
    dc_base = dc_raw & 0x1fffe000u;
    t_off = dc_raw - dc_base;
    if (t_off < 8u || t_off + 8u > ubytes || (t_off & 3u) != 0u) {
        return 0;
    }

    min_tgt = ubytes;
    n_rows = 0u;
    pos = t_off;
    while (pos + 8u <= min_tgt) {
        unsigned int sc_p = zfm_read_u32(b, pos);
        unsigned int rn_p = zfm_read_u32(b, pos + 4u);

        if (sc_p != 0u) {
            unsigned int a = sc_p & 0x1fffffffu;
            if (!zfm_is_dc_in_file(sc_p, dc_base, ubytes) || (a & 1u) != 0u) {
                break;
            }
            if (a - dc_base >= t_off && a - dc_base < min_tgt) {
                min_tgt = a - dc_base;
            }
        }
        if (rn_p != 0u) {
            unsigned int a = rn_p & 0x1fffffffu;
            if (!zfm_is_dc_in_file(rn_p, dc_base, ubytes) || (a & 3u) != 0u) {
                break;
            }
            if (a - dc_base >= t_off && a - dc_base < min_tgt) {
                min_tgt = a - dc_base;
            }
        }
        n_rows++;
        pos += 8u;
    }
    if (n_rows == 0u) {
        return 0;
    }

    zfm_write_u32(b, 4u, target_base + t_off);
    moved++;

    for (r = 0u; r < n_rows; r++) {
        unsigned int row_off = t_off + r * 8u;
        unsigned int sc_p = zfm_read_u32(b, row_off);
        unsigned int rn_p = zfm_read_u32(b, row_off + 4u);
        unsigned int n_br = 0u;

        if (sc_p == 0u) {
            n_br = 1u;
        } else {
            unsigned int sc_off;

            if (zfm_is_dc_in_file(sc_p, dc_base, ubytes)) {
                sc_off = (sc_p & 0x1fffffffu) - dc_base;
                zfm_write_u32(b, row_off, target_base + sc_off);
                moved++;
            } else if (sc_p >= target_base && sc_p < target_base + ubytes) {
                sc_off = sc_p - target_base;
            } else {
                continue;
            }
            while (sc_off + 2u <= ubytes) {
                short w16 = zfm_read_s16(b, sc_off);
                sc_off += 2u;
                if (w16 == -1) { /* SCRIPT_END */
                    n_br++;
                    break;
                } else if (w16 == -2) { /* SCRIPT_BRANCH */
                    n_br++;
                } else if (w16 == -3 || w16 == -4 || w16 == -5) {
                    sc_off += 2u;
                } else if (w16 == -6 || w16 == -7) {
                    while (sc_off + 2u <= ubytes && zfm_read_s16(b, sc_off) >= 0) {
                        sc_off += 2u;
                    }
                } else {
                    break;
                }
            }
        }

        if (rn_p != 0u && n_br > 0u) {
            unsigned int rn_off, br;

            if (zfm_is_dc_in_file(rn_p, dc_base, ubytes)) {
                rn_off = (rn_p & 0x1fffffffu) - dc_base;
                zfm_write_u32(b, row_off + 4u, target_base + rn_off);
                moved++;
            } else if (rn_p >= target_base && rn_p < target_base + ubytes) {
                rn_off = rn_p - target_base;
            } else {
                continue;
            }

            for (br = 0u; br < n_br; br++) {
                while (rn_off + 4u <= ubytes) {
                    unsigned int cp = zfm_read_u32(b, rn_off);
                    rn_off += 4u;
                    if (cp == 0u) {
                        break;
                    }
                    if (zfm_is_dc_in_file(cp, dc_base, ubytes)) {
                        unsigned int soff = (cp & 0x1fffffffu) - dc_base;
                        zfm_write_u32(b, rn_off - 4u, target_base + soff);
                        moved++;
                    }
                }
            }
        }
    }
    return moved;
}

#endif /* ZFIELD_MES_H */
