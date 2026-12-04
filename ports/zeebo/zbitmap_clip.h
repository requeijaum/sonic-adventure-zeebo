/* zbitmap_clip.h — desenho recortado de uma celula de glifo para a janela de mensagens.
 *
 * bitmap_put_char (src/system/util.c) escreve a celula inteira de GLYPH_SIZE x GLYPH_SIZE pixels,
 * mesmo a parte transparente, depois de testar o fim da linha com a largura proporcional do
 * glifo. Perto da borda direita, ou com cursor_x negativo (bitmap_print_centered/_block com texto
 * mais largo que o bitmap), a celula passa dos limites e escreve fora do buffer da textura.
 * tools/gen_patch.py faz o util.c do port chamar esta funcao nesses casos; o caminho normal
 * (celula inteira dentro da textura) continua o original. Teste de host: tests/test_bitmap_clip.c.
 *
 * glyph: size linhas de row_bytes bytes, o bit 0 do primeiro byte e o pixel mais a esquerda.
 * pixels: textura tw x th em Uint16; ink: valor do pixel aceso (0 = transparente).
 */
#ifndef ZBITMAP_CLIP_H
#define ZBITMAP_CLIP_H

static inline void zbitmap_clip_glyph(unsigned short *pixels, int tw, int th, int cx, int cy,
                                      const unsigned char *glyph, int size, int row_bytes,
                                      unsigned short ink)
{
    int row;
    int col;

    for (row = 0; row < size; row++) {
        int y = cy + row;

        if (y < 0 || y >= th) {
            continue;
        }
        for (col = 0; col < size; col++) {
            int x = cx + col;
            int bit = (glyph[row * row_bytes + (col >> 3)] >> (col & 7)) & 1;

            if (x < 0 || x >= tw) {
                continue;
            }
            pixels[y * tw + x] = bit ? ink : 0;
        }
    }
}

#endif
