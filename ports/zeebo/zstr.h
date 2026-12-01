/* zstr.h — implementacoes puras de strncmp e memmove, sem headers de sistema,
 * compartilhadas entre platform/string.c (ARM) e ninja/selftest.c (host). */
#ifndef SA1Z_ZSTR_H
#define SA1Z_ZSTR_H

static inline int zstrncmp(const char *a, const char *b, unsigned int n)
{
    unsigned int i;

    for (i = 0; i < n; i++) {
        unsigned char ca = (unsigned char)a[i];
        unsigned char cb = (unsigned char)b[i];

        if (ca != cb || ca == 0) {
            return (int)ca - (int)cb;
        }
    }
    return 0;
}

static inline void *zmemmove(void *d, const void *s, unsigned int n)
{
    unsigned char *to = (unsigned char *)d;
    const unsigned char *from = (const unsigned char *)s;

    if (to == from || n == 0) {
        return d;
    }
    if (to < from) {
        if ((((unsigned long)to | (unsigned long)from) & 3u) == 0 && n >= 4u) {
            unsigned int *wt = (unsigned int *)to;
            const unsigned int *wf = (const unsigned int *)from;

            for (; n >= 4u; n -= 4u) {
                *wt++ = *wf++;
            }
            to = (unsigned char *)wt;
            from = (const unsigned char *)wf;
        }
        while (n--) {
            *to++ = *from++;
        }
    } else {
        to += n;
        from += n;
        if ((((unsigned long)to | (unsigned long)from) & 3u) == 0 && n >= 4u) {
            unsigned int *wt = (unsigned int *)to;
            const unsigned int *wf = (const unsigned int *)from;

            for (; n >= 4u; n -= 4u) {
                *--wt = *--wf;
            }
            to = (unsigned char *)wt;
            from = (const unsigned char *)wf;
        }
        while (n--) {
            *--to = *--from;
        }
    }
    return d;
}

#endif /* SA1Z_ZSTR_H */
