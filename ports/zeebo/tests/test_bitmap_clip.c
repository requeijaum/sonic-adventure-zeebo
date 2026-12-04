/* Host: cc -O2 -I. tests/test_bitmap_clip.c -o t && ./t
 *
 * Prova que zbitmap_clip_glyph (ports/zeebo/zbitmap_clip.h) nunca escreve fora da textura e que,
 * quando a celula cabe, o resultado e o mesmo do laco original de bitmap_put_char
 * (src/system/util.c). As sondas do relatorio-legendas-ptbr-2026-12-04.md viram casos fixos:
 * cursor x=509 (celula passa da borda direita) e cursor x=-109 (texto centralizado largo demais).
 */
#include <stdio.h>
#include <string.h>

#include "../zbitmap_clip.h"

#define GS 24
#define GR 3
#define TW 512
#define TH 64
#define GUARD 64

static int fails;
#define CHECK(cond, msg) do { if (!(cond)) { printf("FALHA: %s\n", msg); fails++; } } while (0)

/* buffer com guardas de 0xDEAD antes e depois da textura */
static unsigned short mem[GUARD + TW * TH + GUARD];
#define TEX (mem + GUARD)

static void reset(void)
{
    size_t i;

    for (i = 0; i < sizeof(mem) / sizeof(mem[0]); i++) {
        mem[i] = 0xdead;
    }
    for (i = 0; i < (size_t)TW * TH; i++) {
        TEX[i] = 0;
    }
}

static int guards_ok(void)
{
    int i;

    for (i = 0; i < GUARD; i++) {
        if (mem[i] != 0xdead || mem[GUARD + TW * TH + i] != 0xdead) {
            return 0;
        }
    }
    return 1;
}

static int ink_count(void)
{
    int n = 0, i;

    for (i = 0; i < TW * TH; i++) {
        n += TEX[i] != 0;
    }
    return n;
}

/* o laco original de bitmap_put_char, sem o recorte vertical (so para a comparacao) */
static void original(unsigned short *pixels, int cx, int cy, const unsigned char *g, unsigned short ink)
{
    unsigned short *p = pixels + cx + cy * TW;
    int row, i, b;

    for (row = 0; row < GS; row++) {
        for (i = 0; i < GR; i++) {
            unsigned char bits = *g++;

            for (b = 0; b < 8; b++) {
                *p++ = (bits & 1) ? ink : 0;
                bits >>= 1;
            }
        }
        p += TW - GS;
    }
}

int main(void)
{
    unsigned char full[GS * GR];
    unsigned char diag[GS * GR];
    static unsigned short ref[TW * TH];
    int i, cx;

    memset(full, 0xff, sizeof(full));
    memset(diag, 0, sizeof(diag));
    for (i = 0; i < GS; i++) {
        diag[i * GR + (i >> 3)] = (unsigned char)(1u << (i & 7)); /* um pixel por linha, em x = i */
    }

    /* 1. celula inteira dentro da textura: igual ao laco original */
    reset();
    zbitmap_clip_glyph(TEX, TW, TH, 100, 8, diag, GS, GR, 0xffff);
    memset(ref, 0, sizeof(ref));
    original(ref, 100, 8, diag, 0xffff);
    CHECK(memcmp(ref, TEX, sizeof(ref)) == 0, "dentro da textura difere do original");
    CHECK(guards_ok(), "guarda violada (dentro)");

    /* 2. celula na ultima posicao horizontal valida: 488..511, sem recorte */
    reset();
    zbitmap_clip_glyph(TEX, TW, TH, TW - GS, 0, full, GS, GR, 0xffff);
    CHECK(ink_count() == GS * GS, "celula encostada na borda direita perdeu pixels");
    CHECK(guards_ok(), "guarda violada (borda exata)");

    /* 3. sonda x = 509, y = 56: 3 colunas cabem, 21 sao recortadas, e as linhas passam do fim */
    reset();
    zbitmap_clip_glyph(TEX, TW, TH, 509, 56, full, GS, GR, 0xffff);
    CHECK(guards_ok(), "guarda violada (x=509,y=56)");
    CHECK(ink_count() == 3 * (TH - 56), "x=509,y=56 deveria desenhar 3 colunas x 8 linhas");
    CHECK(TEX[56 * TW + 509] == 0xffff && TEX[63 * TW + 511] == 0xffff, "pixels internos ausentes");
    CHECK(TEX[57 * TW + 0] == 0, "pixel vazou para o inicio da linha seguinte");

    /* 4. sonda x = -109 (texto centralizado largo demais): nada antes do buffer */
    reset();
    zbitmap_clip_glyph(TEX, TW, TH, -109, 0, full, GS, GR, 0xffff);
    CHECK(guards_ok(), "guarda violada (x=-109)");
    CHECK(ink_count() == 0, "celula inteiramente a esquerda deveria sumir");

    /* 5. celula parcialmente a esquerda: so as colunas visiveis */
    reset();
    zbitmap_clip_glyph(TEX, TW, TH, -10, 0, full, GS, GR, 0xffff);
    CHECK(guards_ok(), "guarda violada (x=-10)");
    CHECK(ink_count() == (GS - 10) * GS, "x=-10 deveria manter 14 colunas");

    /* 6. quarta linha de texto (y = 84) em textura de 64: tudo fora */
    reset();
    zbitmap_clip_glyph(TEX, TW, TH, 0, 84, full, GS, GR, 0xffff);
    CHECK(guards_ok() && ink_count() == 0, "y=84 deveria ser recortado por completo");

    /* 7. terceira linha (y = 56): so 8 linhas de pixels cabem (diagnostico do relatorio) */
    reset();
    zbitmap_clip_glyph(TEX, TW, TH, 0, 56, full, GS, GR, 0xffff);
    CHECK(ink_count() == GS * (TH - 56), "y=56 deveria manter 8 linhas");

    /* 8. varredura: qualquer cursor num intervalo largo nunca viola as guardas */
    for (cx = -3 * GS; cx <= TW + 2 * GS; cx += 7) {
        int cy;

        for (cy = -2 * GS; cy <= TH + GS; cy += 11) {
            reset();
            zbitmap_clip_glyph(TEX, TW, TH, cx, cy, full, GS, GR, 0xffff);
            if (!guards_ok()) {
                printf("FALHA: guarda violada em x=%d y=%d\n", cx, cy);
                fails++;
                cx = TW + 3 * GS;
                break;
            }
        }
    }

    printf(fails ? "%d falhas\n" : "bitmap_clip: ok\n", fails);
    return fails != 0;
}
