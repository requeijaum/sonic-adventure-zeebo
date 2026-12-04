/* Harness host: le um PVRT (arquivo) e escreve w,h (u32 LE) + RGBA8888 do nivel base, usando o decoder
 * real do port (assets/pvr.c). Uso: pvr_dump in.pvrt out.rgba */
#include <stdio.h>
#include <stdlib.h>
#include "../assets/pvr.h"

int main(int argc, char **argv)
{
    FILE *f;
    unsigned char *buf, *dst;
    long n;
    PvrTexture t;
    int got;
    unsigned int wh[2];

    if (argc < 3) return 2;
    f = fopen(argv[1], "rb");
    if (!f) return 3;
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    buf = malloc((size_t)n);
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) return 4;
    fclose(f);
    if (pvr_scan(buf, (int)n, &t, 1) != 1) return 5;
    dst = malloc((size_t)t.width * t.height * 4);
    got = pvr_decode_rgba8888(&t, buf + t.data_offset, (int)(n - t.data_offset), dst, (int)(t.width * t.height * 4));
    if (got != (int)(t.width * t.height * 4)) return 6;
    f = fopen(argv[2], "wb");
    wh[0] = t.width; wh[1] = t.height;
    fwrite(wh, 4, 2, f); fwrite(dst, 1, (size_t)got, f);
    fclose(f);
    return 0;
}
