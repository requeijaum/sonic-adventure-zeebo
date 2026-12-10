/* Driver de host do sa1_trace_core: gera um traco sintetico deterministico e calcula o FNV-1a de 64 bits
 * de um arquivo. O teste em Python (ports/zeebo/tools/demotrace/test_demotrace.py) reproduz os mesmos
 * numeros e compara linha a linha (paridade C x Python, IT-3). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sa1_trace_core.h"

static unsigned lcg = 12345;

static unsigned next(void)
{
    lcg = lcg * 1103515245u + 12345u;
    return lcg;
}

int main(int argc, char **argv)
{
    char b[TRACE_LINE_MAX + 8];
    int n;

    if (argc >= 3 && !strcmp(argv[1], "fnv64")) {
        static unsigned char buf[1 << 20];
        FILE *f = fopen(argv[2], "rb");
        unsigned hi, lo;
        size_t len;

        if (!f) {
            return 2;
        }
        len = fread(buf, 1, sizeof buf, f);
        fclose(f);
        trace_fnv64(buf, (unsigned)len, &hi, &lo);
        printf("%zu %08x%08x\n", len, hi, lo);
        return 0;
    }
    n = argc > 1 ? atoi(argv[1]) : 100;
    {
        unsigned i;
        unsigned h = 0;
        struct trace_rec r;
        int len;

        for (i = 0; i < (unsigned)n; i++) {
            memset(&r, 0, sizeof r);
            r.seq = i;
            r.smp = i;
            r.on = next();
            r.l = next() & 0xff;
            r.r = next() & 0xffff;
            r.x = (int)(next() & 0xffff) - 32768;
            r.y = (int)(next() & 0xffff) - 32768;
            r.p[0] = next(); r.p[1] = next(); r.p[2] = next();
            r.a[0] = next(); r.a[1] = next(); r.a[2] = next();
            r.v[0] = next(); r.v[1] = next(); r.v[2] = next();
            r.md = next() & 0xff; r.sm = next() & 0xff; r.fl = next() & 0xffff;
            r.c[0] = next(); r.c[1] = next(); r.c[2] = next();
            r.c[3] = next(); r.c[4] = next(); r.c[5] = next();
            r.rn = next() & 0xfffff; r.rs = next() & 3; r.rl = next() & 0x7fff;
            r.f = next() & 0xfff; r.fs = next() & 1; r.ex = next() & 1; r.rt = next();
            h = trace_hash_step(h, &r);
            len = trace_format_step(b, sizeof b, &r, h);
            if (len < 0) {
                return 3;
            }
            fwrite(b, 1, (size_t)len, stdout);
        }
        len = trace_format_end(b, sizeof b, (unsigned)n, (unsigned)n, h);
        fwrite(b, 1, (size_t)len, stdout);
    }
    return 0;
}
