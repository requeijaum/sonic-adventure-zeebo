#include "sa1_trace_core.h"

struct out {
    char *b;
    int n;
    int cap;
    int bad;
};

static void put(struct out *o, char c)
{
    if (o->n >= o->cap) {
        o->bad = 1;
        return;
    }
    o->b[o->n++] = c;
}

static void puts_(struct out *o, const char *s)
{
    while (*s) {
        put(o, *s++);
    }
}

/* hexadecimal minusculo com pelo menos min digitos */
static void put_hex(struct out *o, unsigned v, int min)
{
    char t[8];
    int n = 0;
    int i;

    do {
        t[n++] = "0123456789abcdef"[v & 15];
        v >>= 4;
    } while (v);
    for (i = n; i < min; i++) {
        put(o, '0');
    }
    while (n) {
        put(o, t[--n]);
    }
}

static void put_dec(struct out *o, unsigned v)
{
    char t[10];
    int n = 0;

    do {
        t[n++] = (char)('0' + (v % 10));
        v /= 10;
    } while (v);
    while (n) {
        put(o, t[--n]);
    }
}

static void put_sdec(struct out *o, int v)
{
    if (v < 0) {
        put(o, '-');
        put_dec(o, 0u - (unsigned)v);
    } else {
        put_dec(o, (unsigned)v);
    }
}

static void field_h(struct out *o, const char *k, unsigned v, int min)
{
    put(o, ' ');
    puts_(o, k);
    put(o, '=');
    put_hex(o, v, min);
}

static void field_d(struct out *o, const char *k, unsigned v)
{
    put(o, ' ');
    puts_(o, k);
    put(o, '=');
    put_dec(o, v);
}

static void field_s(struct out *o, const char *k, int v)
{
    put(o, ' ');
    puts_(o, k);
    put(o, '=');
    put_sdec(o, v);
}

#define FNV32_BASIS 0x811C9DC5u
#define FNV32_PRIME 0x01000193u

static unsigned fnv_bytes(unsigned h, unsigned v, int nbytes)
{
    int i;

    for (i = 0; i < nbytes; i++) {
        h ^= (v >> (8 * i)) & 0xff;
        h *= FNV32_PRIME;
    }
    return h;
}

unsigned trace_hash_step(unsigned prev, const struct trace_rec *r)
{
    unsigned h = FNV32_BASIS;
    int i;

    h = fnv_bytes(h, prev, 4);
    h = fnv_bytes(h, r->smp, 4);
    h = fnv_bytes(h, r->on, 4);
    h = fnv_bytes(h, r->l, 2);
    h = fnv_bytes(h, r->r, 2);
    h = fnv_bytes(h, (unsigned)r->x & 0xffff, 2);
    h = fnv_bytes(h, (unsigned)r->y & 0xffff, 2);
    for (i = 0; i < 3; i++) {
        h = fnv_bytes(h, r->p[i], 4);
    }
    for (i = 0; i < 3; i++) {
        h = fnv_bytes(h, r->a[i], 4);
    }
    for (i = 0; i < 3; i++) {
        h = fnv_bytes(h, r->v[i], 4);
    }
    h = fnv_bytes(h, r->md, 1);
    h = fnv_bytes(h, r->sm, 1);
    h = fnv_bytes(h, r->fl, 2);
    for (i = 0; i < 6; i++) {
        h = fnv_bytes(h, r->c[i], 4);
    }
    h = fnv_bytes(h, r->rn, 4);
    h = fnv_bytes(h, r->rs, 4);
    h = fnv_bytes(h, r->rl, 2);
    return h;
}

int trace_format_step(char *buf, int cap, const struct trace_rec *r, unsigned h)
{
    struct out o;

    o.b = buf;
    o.n = 0;
    o.cap = cap;
    o.bad = 0;
    put(&o, 'T');
    field_d(&o, "seq", r->seq);
    field_d(&o, "smp", r->smp);
    field_h(&o, "on", r->on, 8);
    field_h(&o, "l", r->l, 2);
    field_h(&o, "r", r->r, 2);
    field_s(&o, "x", r->x);
    field_s(&o, "y", r->y);
    field_h(&o, "px", r->p[0], 8);
    field_h(&o, "py", r->p[1], 8);
    field_h(&o, "pz", r->p[2], 8);
    field_h(&o, "ax", r->a[0], 8);
    field_h(&o, "ay", r->a[1], 8);
    field_h(&o, "az", r->a[2], 8);
    field_h(&o, "vx", r->v[0], 8);
    field_h(&o, "vy", r->v[1], 8);
    field_h(&o, "vz", r->v[2], 8);
    field_h(&o, "md", r->md, 2);
    field_h(&o, "sm", r->sm, 2);
    field_h(&o, "fl", r->fl, 4);
    field_h(&o, "cx", r->c[0], 8);
    field_h(&o, "cy", r->c[1], 8);
    field_h(&o, "cz", r->c[2], 8);
    field_h(&o, "ca", r->c[3], 8);
    field_h(&o, "cb", r->c[4], 8);
    field_h(&o, "cc", r->c[5], 8);
    field_d(&o, "rn", r->rn);
    field_d(&o, "rs", r->rs);
    field_h(&o, "rl", r->rl, 4);
    field_h(&o, "h", h, 8);
    puts_(&o, " |");
    field_d(&o, "f", r->f);
    field_d(&o, "fs", r->fs);
    field_d(&o, "ex", r->ex);
    field_h(&o, "rt", r->rt, 8);
    put(&o, '\n');
    return o.bad ? -1 : o.n;
}

int trace_format_end(char *buf, int cap, unsigned seq, unsigned smp, unsigned h)
{
    struct out o;

    o.b = buf;
    o.n = 0;
    o.cap = cap;
    o.bad = 0;
    put(&o, 'E');
    field_d(&o, "seq", seq);
    field_d(&o, "smp", smp);
    field_h(&o, "h", h, 8);
    put(&o, '\n');
    return o.bad ? -1 : o.n;
}

/* h * 0x100000001b3 mod 2^64, com h = (hi, lo): h*0x1b3 + (h << 40) */
void trace_fnv64(const unsigned char *p, unsigned n, unsigned *hi, unsigned *lo)
{
    unsigned h = 0xcbf29ce4u;
    unsigned l = 0x84222325u;
    unsigned i;
    unsigned a;
    unsigned b;
    unsigned t0;
    unsigned t1;
    unsigned nl;
    unsigned nh;

    for (i = 0; i < n; i++) {
        l ^= p[i];
        a = l & 0xffff;
        b = l >> 16;
        t0 = a * 435u;
        t1 = b * 435u + (t0 >> 16);
        nl = (t1 << 16) | (t0 & 0xffff);
        nh = h * 435u + (t1 >> 16) + (l << 8);
        h = nh;
        l = nl;
    }
    *hi = h;
    *lo = l;
}

int trace_format_kv(char *buf, int cap, const char *key, const char *val)
{
    struct out o;

    o.b = buf;
    o.n = 0;
    o.cap = cap;
    o.bad = 0;
    put(&o, '#');
    puts_(&o, key);
    put(&o, '=');
    puts_(&o, val);
    put(&o, '\n');
    return o.bad ? -1 : o.n;
}

int trace_format_dec(char *buf, int cap, const char *key, unsigned val)
{
    struct out o;

    o.b = buf;
    o.n = 0;
    o.cap = cap;
    o.bad = 0;
    put(&o, '#');
    puts_(&o, key);
    put(&o, '=');
    put_dec(&o, val);
    put(&o, '\n');
    return o.bad ? -1 : o.n;
}

int trace_format_hex64(char *buf, int cap, const char *key, unsigned hi, unsigned lo)
{
    struct out o;

    o.b = buf;
    o.n = 0;
    o.cap = cap;
    o.bad = 0;
    put(&o, '#');
    puts_(&o, key);
    put(&o, '=');
    put_hex(&o, hi, 8);
    put_hex(&o, lo, 8);
    put(&o, '\n');
    return o.bad ? -1 : o.n;
}
